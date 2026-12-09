"""A stand-in for the cloud's batch endpoint, for the firmware's own tests while
the backend's slice is not there: the firmware is one step ahead (K-119).

    python tools/test_server.py [--port 8080]

POST /batch, plain HTTP on 127.0.0.1 only. For each request it:
 1  reads the COSE_Sign1 (tag 18, the one shape of cose.py) and checks the
    signature with the TEST device key (samples/protocol/v1/keys);
 2  decodes the Batch and prints it;
 3  answers HTTP 200 with a reply signed by the TEST cloud key: ack_batch, the
    batch's digest, the server time, and a fault_ack for every fault report.
Anything it cannot verify gets HTTP 400 and no body - a class-1 failure for the
device (FW-9 §8). It never refuses, defers or sends commands: those are the
backend's rules, tested there.

TEST ONLY: test keys, no TLS, no state between requests, no store.
"""

import argparse
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import cbor2  # noqa: E402
from google.protobuf import text_format  # noqa: E402

from devicecontract import buf, cose, keys  # noqa: E402
from devicecontract.schema import Schema  # noqa: E402

V1 = "ubisum.device.protocol.v1"
CONTENT_TYPE = 'application/cose; cose-type="cose-sign1"'
MAX_REQUEST = 64 * 1024


class Refused(Exception):
    """A request the server cannot verify: HTTP 400."""


class Cloud:
    def __init__(self, schema: Schema):
        self.batch_class = schema.message_class(f"{V1}.Batch")
        self.reply_class = schema.message_class(f"{V1}.Reply")
        self.cloud = keys.load(keys.TEST_CLOUD)
        self.device = keys.load(keys.TEST_DEVICE)

    def answer(self, body: bytes) -> bytes:
        protected, payload, signature = self._open(body)
        batch = self.batch_class()
        try:
            batch.ParseFromString(payload)
        except Exception as error:
            raise Refused(f"the payload is not a Batch: {error}")
        if batch.device_id != self.device.kid:
            raise Refused("device_id is not the protected kid")
        print(text_format.MessageToString(batch, as_utf8=True), flush=True)

        reply = self.reply_class()
        reply.v = batch.v
        reply.device_id = batch.device_id
        reply.batch_digest = cose.batch_digest(protected, payload, signature)
        reply.ack_batch = batch.batch_id
        reply.server_time_unix_s = int(time.time())
        self._acknowledge_faults(batch, reply)
        return cose.sign_message(self.cloud.private, self.cloud.kid, reply.SerializeToString(deterministic=True))

    def _open(self, body: bytes) -> tuple[bytes, bytes, bytes]:
        try:
            message = cbor2.loads(body)
        except Exception as error:
            raise Refused(f"not CBOR: {error}")
        if not isinstance(message, cbor2.CBORTag) or message.tag != 18 or len(message.value) != 4:
            raise Refused("not a tagged COSE_Sign1")
        protected, unprotected, payload, signature = message.value
        if not all(isinstance(part, bytes) for part in (protected, payload, signature)) or unprotected != {}:
            raise Refused("not the one shape of the envelope")
        if cose.message(protected, payload, signature) != body:
            raise Refused("not in the shortest form")
        if protected != cose.protected_header(self.device.kid):
            raise Refused("the protected header is not {1: -7, 4: the test device's kid}")
        if not cose.verify(self.device.public, cose.signing_input(protected, payload), signature):
            raise Refused("the signature does not verify")
        return protected, payload, signature

    @staticmethod
    def _acknowledge_faults(batch, reply) -> None:
        for item in batch.items:
            if item.WhichOneof("body") != "fault_report":
                continue
            report = item.fault_report
            reply.fault_ack.record_id = report.record_id
            ids = [row.fault_id for row in report.rows]
            if report.HasField("accumulators"):
                ids.append(report.accumulators.fault_id)
            if report.HasField("degraded"):
                ids.append(report.degraded.fault_id)
            merged = sorted(set(reply.fault_ack.fault_ids) | set(ids))
            del reply.fault_ack.fault_ids[:]
            reply.fault_ack.fault_ids.extend(merged)


def handler_for(cloud: Cloud):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_POST(self):
            length = int(self.headers.get("Content-Length", "0"))
            if self.path != "/batch" or not 0 < length <= MAX_REQUEST:
                self._send(404 if self.path != "/batch" else 400, b"")
                return
            body = self.rfile.read(length)
            try:
                self._send(200, cloud.answer(body))
            except Refused as reason:
                print(f"refused ({len(body)} B): {reason}", flush=True)
                self._send(400, b"")

        def _send(self, status: int, body: bytes):
            self.send_response(status)
            if body:
                self.send_header("Content-Type", CONTENT_TYPE)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    return Handler


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    cose.deterministic_self_test()
    cloud = Cloud(Schema(buf.build()))
    server = ThreadingHTTPServer(("127.0.0.1", args.port), handler_for(cloud))
    print(f"TEST server: POST http://127.0.0.1:{args.port}/batch", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
