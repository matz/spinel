# The value of a multiple assignment into Hash keys: a key that is nil when it is read stays nil, whatever a later index assigns
def t(name)
  $l = []
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hit(v) = ($l << v; v)
t("nil key") { h = {}; k = nil; r = (h[k], h[(k = "b"; k)] = 8, 9); [h, r] }
t("nil key statement") { h = {}; k = nil; h[k], h[(k = "b"; k)] = 8, 9; h }
t("string key") { h = {}; k = "a"; r = (h[k], h[(k = "b"; k)] = 8, 9); [h, r] }
t("int key") { a = [0, 0, 0]; k = 0; r = (a[k], a[(k = 2; k)] = 8, 9); [a, r] }
t("int nil key") { h = {}; k = nil; r = (h[k], h[(k = 3; k)] = 8, 9); [h, r] }
t("sym nil key") { h = {}; k = nil; r = (h[k], h[(k = :s; k)] = 8, 9); [h, r] }
t("array nil key") { h = {}; k = nil; r = (h[k], h[(k = [1]; k)] = 8, 9); [h, r] }
t("last value") { h = {}; k = nil; r = (h[(k = "b"; k)], h[k] = 8, 9); [h, r] }
t("three") { h = {}; k = nil; r = (h[k], h[(k = "b"; k)], h[(k = "c"; k)] = 7, 8, 9); [h, r] }
t("receiver swap") { a = {}; b = {}; h = a; r = (h[1], h[(h = b; 2)] = 8, 9); [a, b, r] }
t("order") { h = {}; k = nil; r = (h[hit(1)], h[(k = hit("b"); k)] = hit(8), hit(9)); [h, r, $l] }
t("rhs reads") { h = {}; k = nil; r = (h[k], h[(k = "b"; k)] = k, k); [h, r] }
t("arg of call") { h = {}; k = nil; p((h[k], h[(k = "b"; k)] = 8, 9)); h }
t("splat") { h = {}; k = nil; r = (h[k], *h[(k = "b"; k)] = 8, 9, 10); [h, r] }
t("float key") { h = {}; k = nil; r = (h[k], h[(k = 1.5; k)] = 8, 9); [h, r] }
t("object key") { h = {}; k = nil; r = (h[k], h[(k = [1, "a"]; k)] = 8, 9); [h, r] }
t("mixed keys") { h = { 1 => 2, "z" => 3 }; k = 1; r = (h[k], h[(k = 5; k)] = 8, 9); [h, r] }
t("boxed receiver") { h = [{}, 1][0]; k = nil; r = (h[k], h[(k = "b"; k)] = 8, 9); [h, r] }
t("boxed array") { a = [[0, 0, 0], 1][0]; k = 0; r = (a[k], a[(k = 2; k)] = 8, 9); [a, r] }
t("mutated key") { h = { 1 => 2 }; k = +"a"; r = (h[k], h[(k << "b"; k)] = 8, 9); [h, r] }
t("nil array index") { a = [0, 0]; k = nil; r = (a[k], a[(k = 1; k)] = 8, 9); [a, r] }
