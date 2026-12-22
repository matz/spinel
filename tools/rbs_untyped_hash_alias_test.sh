#!/bin/sh
# --rbs reads `Hash[untyped, untyped]` as the boxed-key Hash. A String-keyed
# Hash the program keeps filling after storing it (`@form = fields`, then
# `fields[k] = v`), or one a method builds and returns, reached a slot so
# declared: widening it is a copy, so the store was refused, and
# --strict-rbs refused the seed that gave way, though the declaration allows
# any Hash. Checks that it compiles under --strict-rbs and runs as Ruby
# does. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/rbs-untyped-hash-alias.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir -p "$tmp/sig"

cat > "$tmp/main.rb" <<'RB'
class Req
  def initialize(raw) = @raw = raw

  def form
    fields = {}
    @form = fields
    @raw.split("&").each do |pair|
      k, v = pair.split("=")
      fields[k] = v
    end
    @form
  end

  def headers = @headers ||= parse(@raw)

  private

  def parse(raw)
    h = {}
    raw.split("&").each { |pair| h[pair.split("=")[0]] = "x" }
    h
  end
end

r = Req.new("a=1&b=2")
p r.form
p r.headers
p r.headers.equal?(r.headers)
RB
cat > "$tmp/sig/main.rbs" <<'RBS'
class Req
  def initialize: (String raw) -> void
  def form: () -> Hash[untyped, untyped]
  def headers: () -> Hash[untyped, untyped]
end
RBS
printf '%s\n' '{"a" => "1", "b" => "2"}' '{"a" => "x", "b" => "x"}' true > "$tmp/expected"
if ! "$SPINEL" --rbs "$tmp/sig" --strict-rbs "$tmp/main.rb" -o "$tmp/main" > "$tmp/log" 2>&1; then
  grep -v '^warning' "$tmp/log" | tail -n 5 >&2
  echo "rbs-untyped-hash-alias-test: FAIL (a Hash[untyped, untyped] slot refused a String-keyed Hash)"
  exit 1
fi
"$tmp/main" > "$tmp/out" 2>&1 && cmp -s "$tmp/out" "$tmp/expected" || {
  echo "rbs-untyped-hash-alias-test: FAIL (output differs from Ruby's)"
  exit 1
}
# An explicit non-Hash result must still contradict this signature.
echo 'class Req; def form = 42; end; puts Req.new.form' > "$tmp/bad.rb"
printf 'class Req\n  def form: () -> Hash[untyped, untyped]\nend\n' > "$tmp/sig/main.rbs"
if "$SPINEL" --rbs "$tmp/sig" --strict-rbs "$tmp/bad.rb" -c -o "$tmp/bad.c" > "$tmp/log" 2>&1 ||
   ! grep -q -- '--strict-rbs.*form' "$tmp/log"; then
  cat "$tmp/log" >&2
  echo "rbs-untyped-hash-alias-test: FAIL (expected a return type contradiction)"
  exit 1
fi
echo "rbs-untyped-hash-alias-test: pass"
