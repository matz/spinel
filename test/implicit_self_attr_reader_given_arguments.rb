# A receiverless call of the class's own attr reader takes no argument:
# one raises ArgumentError, after the arguments have run.
class Engine
  attr_reader :val

  def initialize = @val = 7
  def lit = val(1)
  def two = val(1, 2)
  def splat(*a) = val(*a)
  def mixed(*a) = val(0, *a)
  def kw = val(a: 1)
  def dsplat(**h) = val(**h)
  def run = val(seen(:run))
  def seen(x) = (print(x, " "); x)
  def blocked = val { 1 }
  def empty = val()
end

class Sub < Engine
end

def val = 0

def try
  p yield
rescue ArgumentError => e
  puts e.message
end

[Engine.new, Sub.new].each do |o|
  try { o.lit }
  try { o.two }
  try { o.splat }
  try { o.splat(1, 2, 3) }
  try { o.mixed }
  try { o.kw }
  try { o.dsplat }
  try { o.dsplat(a: 1, b: 2) }
  try { o.run }
  try { o.blocked }
  try { o.empty }
end
