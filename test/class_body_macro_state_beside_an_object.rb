# An instance variable of a class body is given to a method of the program's,
# and one is put into a String. No code of the program's reaches the class's
# state by the class's name, so a macro after them still knows it.
class Page
  def show(x) = "page #{x}"
end

module Macros
  def make
    define_method("title_#{@list.size}") { 1 }
  end
end

class Given
  extend Macros
  @list = [:a]
  [1, 2].each { |n| @last = n }
  puts Page.new.show(@last)
  make
end
p Given.instance_methods(false)

class Written
  extend Macros
  @list = [:a, :b]
  @one = 1
  puts "one: #{@one}"
  make
end
p Written.instance_methods(false)
