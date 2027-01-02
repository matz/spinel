# `h.fetch(k) { raise ... }` is the element or raises: it keeps the element's type.
class At
  def hash_at(h, k) = h.fetch(k) { raise KeyError, "no" }
  def array_at(a, i) = a.fetch(i) { |x| raise IndexError, "no #{x}" }
  def name_at(h, k) = h.fetch(k) { exit 1 }
  def or_zero(h, k)
    h.fetch(k) { return 0 }
  end
  def env_at(k) = ENV.fetch(k) { raise "unset" }
  # (a `next` and a `break` give values)
  def next_at(h, k) = h.fetch(k) { |x| next "next" if x > 3; raise "no" }
  def break_at(h, k) = h.fetch(k) { break "break" }
end
# (and so does a raise of the class's own)
class Own
  def raise(message) = message
  def own_at(h, k) = h.fetch(k) { raise "no" }
end
o = At.new
p o.hash_at({ 1 => 2 }, 1), o.array_at([1, 2], 1), o.name_at({ 1 => "a" }, 1), o.or_zero({ 1 => 2 }, 3), o.env_at("PATH").size
p o.next_at({ 1 => 2 }, 5), o.break_at({ 1 => 2 }, 5), Own.new.own_at({ 1 => 2 }, 5)
