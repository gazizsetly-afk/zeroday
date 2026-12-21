#!/usr/bin/env bash
# Быстрая проверка API: bash tests/smoke.sh http://127.0.0.1:8080
set -u
U=$1; J=$(mktemp); fail=0; name="t$(date +%s)"
check() { # название, ожидание, параметры curl
  local title=$1 want=$2; shift 2
  local got; got=$(curl -s -i -m 20 "$@")
  if grep -qE -- "$want" <<<"$got"; then echo "ok   $title"; else echo "FAIL $title"; echo "$got" | head -20; fail=1; fi
}
for _ in $(seq 20); do curl -s -o /dev/null -m 2 "$U/" && break; sleep 0.5; done
check "главная" "200 OK" "$U/"
check "модуль js" "text/javascript" "$U/js/app.js"
check "база закрыта" " 404 " "$U/data/zeroday.db"
check "выход из папки" " 40[04] " --path-as-is "$U/../data/zeroday.db"
check "короткий пароль" " 400 " -d "username=$name&password=123" "$U/api/register"
check "регистрация" "201 Created" -c "$J" -d "username=$name&password=smoke-test-1" "$U/api/register"
check "имя занято" " 409 " -d "username=$name&password=smoke-test-1" "$U/api/register"
check "очки" '"pin":70' -b "$J" -d "game=pin&score=70" "$U/api/score"
check "рекорд не падает" '"pin":70' -b "$J" -d "game=pin&score=10" "$U/api/score"
check "лишние очки" " 400 " -b "$J" -d "game=pin&score=101" "$U/api/score"
check "очки гостя" " 401 " -d "game=pin&score=50" "$U/api/score"
check "рейтинг" "$name" "$U/api/leaderboard"
check "неверный пароль" " 401 " -d "username=$name&password=wrong" "$U/api/login"
check "вход и Secure" "Set-Cookie:.*Secure" -H "X-Forwarded-Proto: https" -d "username=$name&password=smoke-test-1" "$U/api/login"
check "выход" '"user":null' -b "$J" -d x= "$U/api/logout"
check "сеанс закрыт" '"user":null' -b "$J" "$U/api/me"
rm -f "$J"; exit $fail
