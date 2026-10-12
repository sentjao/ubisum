# Чистая бизнес-логика. Зависимостей от ESP-IDF нет намеренно —
# пустые REQUIRES/PRIV_REQUIRES и держат слой чистым.
idf_component_register(
    SRCS "src/StateMachine.cpp" "src/Names.cpp"
    INCLUDE_DIRS "include"
)
