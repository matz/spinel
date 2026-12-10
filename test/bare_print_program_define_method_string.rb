# A print the program defines with define_method and a string is its own: a
# bare call to it is given no $_
class C
  define_method("print") { |x = 7| x }
  def run = print
end
p C.new.run
