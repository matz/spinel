# A print the program defines with define_method and a symbol is its own: a
# bare call to it is given no $_
class Baz
  define_method(:print) { |x = 7| x }
  def run = print
end
p Baz.new.run
