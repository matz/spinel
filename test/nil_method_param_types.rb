# A method of a reopened NilClass called with arguments of several classes, on
# variables that may be nil: its parameter takes each of them.
class NilClass
  def ==(o) = :nil_eq
  def <=>(o) = [:cmp, o]
  def eql?(o) = [:eql, o]
  def [](o) = [:at, o]
  def +(o) = [:plus, o]
  def one(o) = [:one, o]
  def two(o, q) = [:two, o, q]
  def opt(o, q = 3) = [:opt, o, q]
  def rest(*o) = [:rest, *o]
end

def int(i) = i > 0 ? 4 : nil
def list(i) = i > 0 ? [7] : nil
def text(i) = i > 0 ? "s" : nil
def table(i) = i > 0 ? { a: 1 } : nil

def try
  p yield
rescue NoMethodError => e
  puts e.class
end

[1, 0].each do |i|
  n = int(i)
  l = list(i)
  s = text(i)
  h = table(i)
  p((n == 4), (l == [7]))
  p((l == "x"), (s == "s"), (h == { a: 1 }))
  p((n <=> 4), (l <=> 7), (s <=> "s"))
  p n.eql?(4), l.eql?(7), s.eql?("s")
  p l[0], s["s"], h[:a], n[0]
  p n + 4, s + "t"
  try { l.one(:l) }
  try { n.one(4) }
  try { s.two(1, "s") }
  try { n.two("a", 2) }
  try { n.opt(4) }
  try { l.opt(1.5, "q") }
  try { l.rest(7, 1) }
  try { s.rest("s") }
  try { s.send(:one, :sym) }
  try { n.send(:one, 2.5) }
  try { l&.one(nil) }
end
