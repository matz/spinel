# A print the program defines by alias is its own: a bare call to it is
# given no $_
class Foo
  def text = "ok"
  alias print text
  def run = print
end
p Foo.new.run
