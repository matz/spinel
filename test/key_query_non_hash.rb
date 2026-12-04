# key? and has_key? are Hash methods, and include? and member? come from
# Enumerable or the class: an Array, a Range, a Struct, a Set or an object
# of a plain class raises NoMethodError for the names it lacks
require "set"
class Plain; end
class En; include Enumerable; def each; yield 1; yield 2; end; end
class Kq; def key?(k) = k == :z; def include?(x) = :own; end
S = Struct.new(:a)
def s(o, n, *a) = o.public_send(n, *a)
recvs = [Plain.new, En.new, Kq.new, S.new(1), Set[1], [1], (1..3), { 1 => 2 }, "ab"]
recvs.each do |o|
  p %i[key? has_key? include? member?].map { |m| [(o.public_send(m, 1) rescue $!.class), (s(o, m, 1) rescue $!.class)] }
  p [(o.key?(1) rescue $!.class), (o.has_key?(1) rescue $!.class), (o.include?(1) rescue $!.class), (o.member?(1) rescue $!.class)]
end
