# The value side of a call that NilClass has a method for: the arguments run
# in order before the builtin refuses one, and a Symbol in a variable is
# written as CRuby writes it.
class NilClass
  def clamp(a, b) = [:nil, a, b]
  def between?(a, b) = [:nil, a, b]
  def divmod(a) = [:nil, a]
  def fdiv(a) = [:nil, a]
  def upto(a) = [:nil, a]
end

def int(i) = i > 0 ? 5 : nil
def flo(i) = i > 0 ? 7.5 : nil

def try
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

bad = :bad
odd = :"a b"
[1, 0].each do |i|
  n = int(i)
  f = flo(i)
  try { int(i).clamp("x", (puts("evaluated"); 9)) }
  try { n.between?("x", (puts("evaluated"); 9)) }
  try { n.between?((puts("first"); 1), (puts("second"); :y)) }
  try { n.divmod(bad) }
  try { n.divmod(odd) }
  try { n.divmod(:bad) }
  try { f.divmod(bad) }
  try { f.divmod((puts("evaluated"); "x")) }
  try { n.fdiv(bad) }
  try { n.between?(bad, 9) }
  try { f.between?(1, odd) }
  try { n.upto(bad) { |x| p x } }
end

# between? compares the lower bound first
[1, 0].each do |i|
  n = int(i)
  f = flo(i)
  try { n.between?(6, bad) }
  try { n.between?(6, "s") }
  try { n.between?((puts("low"); 6), (puts("high"); [1])) }
  try { f.between?(8, nil) }
  try { n.between?(1, bad) }
  try { n.between?(2r, 9) }
  try { n.between?(9, 2r) }
end
