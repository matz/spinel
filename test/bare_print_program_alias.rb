# A print the program defines by alias (or alias_method, or define_method
# with a symbol) is its own: a bare call to it is given no $_
class Foo
  def text = "ok"
  alias print text
  def run = print
end
p Foo.new.run
class Bar
  def text = "ok"
  alias_method :print, :text
  def run = print
end
p Bar.new.run
class Baz
  define_method(:print) { |x = 7| x }
  def run = print
end
p Baz.new.run
