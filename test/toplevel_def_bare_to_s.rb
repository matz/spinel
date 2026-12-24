def who = to_s
class Foo
  def to_s = "a Foo"
  def ask = who
end
puts who
puts Foo.new.ask
