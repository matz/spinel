def try
  p yield
rescue ArgumentError, TypeError, FrozenError => e
  p [e.class, e.message]
end

# storage: takes a copy of the Hash, with its default
h = Hash.new(7)
h[:a] = 1
try { Fiber.new(storage: h) { [Fiber[:a], Fiber[:q], Fiber.current.storage, Fiber.current.storage.default] }.resume }
try { Fiber.new(storage: h) { Fiber[:q] = 2; Fiber[:a] = nil; [Fiber[:q], Fiber[:a], Fiber.current.storage] }.resume }
p h
g = Hash.new { |hash, key| hash[key] = [hash.class, key] }
try { Fiber.new(storage: g) { [Fiber[:q], Fiber.current.storage] }.resume }
p g
try { Fiber.new(storage: Hash.new { raise ArgumentError, "no key" }) { Fiber[:q] }.resume }
try { Fiber.new(storage: { a: 1 }) { [Fiber[:a], Fiber[:q]] }.resume }

# a Fiber, a Thread and an Enumerator made in the Fiber have the storage too
try { Fiber.new(storage: h) { Fiber.new { [Fiber[:a], Fiber[:q]] }.resume }.resume }
try { Fiber.new(storage: h) { Thread.new { [Fiber[:a], Fiber[:q]] }.value }.resume }
try { Fiber.new(storage: h) { Enumerator.new { |y| y << Fiber[:q] }.next }.resume }
try { Fiber.new(storage: h) { Fiber.new(storage: { b: 2 }) { [Fiber[:a], Fiber[:b]] }.resume }.resume }

# nil is no storage, true is that of the current Fiber
Fiber[:m] = 6
try { Fiber.new { Fiber[:m] }.resume }
try { Fiber.new(storage: true) { Fiber[:m] }.resume }
try { Fiber.new(storage: nil) { [Fiber[:m], Fiber.current.storage] }.resume }
try { Fiber.new(storage: {}) { [Fiber[:m], Fiber.current.storage] }.resume }

# errors
try { Fiber.new(storage: "x") { } }
try { Fiber.new(storage: false) { } }
try { Fiber.new(storage: { "a" => 1 }) { } }
try { Fiber.new(storage: { a: 1 }.freeze) { } }
try { Fiber.new(name: 1) { } }
try { Fiber.new(storage: h, name: 1, "x" => 2) { } }
try { Fiber.new(1, storage: h) { } }
try { Fiber.new(name: 1) }
try { Fiber.new(storage: h) }

# blocking:
try { Fiber.new(blocking: true) { Fiber.current.blocking? }.resume }
try { Fiber.new(blocking: false) { Fiber.current.blocking? }.resume }
try { Fiber.new(blocking: true, storage: h) { [Fiber.current.blocking?, Fiber[:a]] }.resume }

# no keywords
try { Fiber.new(**{}) { |x| x }.resume(8) }
try { Fiber.new({ storage: h }) { Fiber[:a] }.resume }

# a subclass
class Named < Fiber
  def initialize(name, &) = super(storage: { name: name }, &)
end
class Plain < Fiber; end
try { Named.new("n") { Fiber[:name] }.resume }
try { Plain.new(storage: h) { Fiber[:q] }.resume }
try { Plain.new(name: 1) { } }
