# A conversion a builtin makes of its argument meets no method where the class
# does not define it yet: a TypeError then, or for a splat the object itself,
# and the method once its def, or an alias, has run. A subclass is no
# different.
class Late
  def text = "t"
  def one = 1
  def parts = [5]
end
class LateSub < Late; end

def try
  p yield
rescue TypeError => e
  puts e.message
end
def typed(x)
  try { "x" + x }
  try { "at".include?(x) }
  try { [10, 20][x] }
  try { [0] + x }
  try { [*x, 8].size }
end
def sub(x)
  try { "x" + x }
  try { [10, 20][x] }
  try { [0] + x }
  try { [*x, 8].size }
end
def boxed(x)
  try { "x" + x }
  try { [10, 20][x] }
  try { [*x, 8].size }
end

a = Late.new
b = LateSub.new
typed(a)
sub(b)
boxed([a, 1][0])

class Late
  alias to_str text
  def to_int = one
  alias to_ary parts
  def to_a = [1, 2, 3]
end
typed(a)
sub(b)
boxed([a, 1][0])

# Inside the class's own body, ahead of the def.
class Early
  def self.cat(x) = [0] + x
  try { cat(new) }
  def parts = [6]
  alias to_ary parts
  try { cat(new) }
end

# In a later body of the class, past the making of another class: no object is
# there yet, unless that class's own body makes one.
class Tail; end
class Tail
  Missing = Class.new(StandardError)
  def to_str = "tail"
end
boxed([Tail.new, 1][0])

class Peek
  def text = "peek"
end
class Peek
  Seen = Class.new(StandardError) do
    try { "x" + [Peek.new, 1][0] }
  end
  alias to_str text
end
try { "x" + [Peek.new, 1][0] }

class Base
  def self.inherited(sub)
    super
    try { "x" + [Hooked.new, 1][0] }
  end
end
class Hooked; end
class Hooked
  Made = Class.new(Base)
  def to_str = "hooked"
end
try { "x" + [Hooked.new, 1][0] }
