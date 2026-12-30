require_relative "getkw"
def check(hash, rest = false, extract = true)
  p GetKw.read(hash, rest, extract)
rescue ArgumentError => e
  p e.message
ensure
  p hash
end

check({b: 1, a: nil, d: false})
check({a: 1, b: 2, e: 3}, true)
check({a: 1, b: 2, c: 3}, false, false)
check({a: 1, b: 2, x: 3}, false, false)
check({a: 1, b: 2, e: 3, "f" => 4})
check({b: 1, d: 2})
check({})
check(nil)
check({b: 1, c: 2}, false, false)
p GetKw.options(nil), GetKw.options({a: nil}), GetKw.options({b: 2})
