# A method of a reopened NilClass whose name a builtin class has too, with a
# result of another type: a nil that is otherwise an Array, a Hash, a String,
# an Integer or a Float runs nil's method, and its value keeps its own type.
class NilClass
  def first = :nil_first
  def size = :nil_size
  def keys = "no keys"
  def fetch(k, d = 0) = [:nil_fetch, k, d]
  def join(sep = ",") = [sep]
  def upcase = 7
  def empty? = nil
  def chars = :nil_chars
  def index(x) = "at " + x.to_s
  def abs = "nil abs"
  def succ = nil
  def pow(n) = [n]
  def even? = :neither
  def floor = [:floor]
  def to_s = "nil!"
  def to_i = :nil_to_i
end

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{label}: #{e.class}"
end

def pick(i, v) = i > 0 ? v : nil
def list(i) = i > 0 ? [3, 4] : nil
def words(i) = i > 0 ? ["a", "b"] : nil
def table(i) = i > 0 ? { a: 1 } : nil
def text(i) = i > 0 ? "str" : nil
def int(i) = i > 0 ? -5 : nil
def float(i) = i > 0 ? 2.5 : nil

class Holder
  attr_reader :list, :table, :text, :int, :float
  def initialize(i)
    @list = list_for(i)
    @table = i > 0 ? { a: 1 } : nil
    @text = i > 0 ? "str" : nil
    @int = i > 0 ? -5 : nil
    @float = i > 0 ? 2.5 : nil
  end
  def list_for(i) = i > 0 ? [3, 4] : nil
  def own = [@list.first, @list.size, @table.keys, @text.upcase, @int.abs, @float.floor, @float.to_i]
end

$calls = 0
def counted(i)
  $calls += 1
  int(i)
end

2.times do |i|
  l = list(i)
  w = words(i)
  h = table(i)
  t = text(i)
  n = int(i)
  f = float(i)
  try("array") { [l.first, l.size, l.join("-"), w.first, w.join] }
  try("hash") { [h.size, h.keys, h.fetch(:a)] }
  try("string") { [t.upcase, t.empty?, t.chars, t.index("t"), t.size] }
  try("integer") { [n.abs, n.succ, n.pow(2), n.even?, n.to_s, n.to_i] }
  try("float") { [f.abs, f.floor, f.to_i] }
  o = Holder.new(i)
  try("ivar") { o.own }
  try("reader") { [o.list.first, o.table.size, o.text.upcase, o.int.abs, o.float.floor] }
  try("once") { [counted(i).abs, $calls] }
  try("order") { [t.index(($calls += 1).to_s), $calls] }
  try("safe") { [n&.abs, t&.upcase] }
  a = n.abs
  try("kept") { a.is_a?(Integer) ? a + 1 : a + "!" }
  s = t.upcase
  try("kept") { s.is_a?(String) ? s + "?" : s * 2 }
  n.abs
  t.upcase
  puts "text: #{n.abs} #{t.size}"
  puts "if" if t.empty?
end
