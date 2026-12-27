# Enumerable's methods walk the each that stands at the call, through the class
# that defines it and through a subclass; once it is removed they raise the
# NoMethodError of each.
class Bag
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
class SubBag < Bag; end
def try
  p yield
rescue NoMethodError => e
  puts e.message.sub(/instance of \w+/, "instance")
end
def walk(x)
  try { x.each_with_index.to_a }
  try { x.map { |v| v + 1 } }
  try { x.select { |v| v > 1 } }
  try { x.inject { |s, v| s + v } }
  try { x.first }
  try { x.sort }
  try { x.include?(2) }
  try { x.to_a }
  try { [*x] }
  try { x.each_with_object([]) { |v, acc| acc << v } }
end
def index(x)
  x.each_with_index { |v, i| puts "#{i}:#{v}" }
  x.each_with_object("t") { |v, s| puts s + v.to_s }
end
b = Bag.new
s = SubBag.new
walk(b)
walk(s)
index(b)
index(s)
s.each_with_index { |v, i| p [v, i] }
class Bag
  def each
    yield 7
  end
end
walk(b)
walk(s)
index(b)
index(s)
s.each_with_index { |v, i| p [v, i] }
class Bag
  remove_method :each
end
walk(b)
walk(s)
