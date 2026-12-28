# dup and clone of a boxed object made before the class's one initialize_copy
# is defined run none; a copy made after it runs it.
class Page
  attr_reader :log
  def initialize = @log = ["made"]
end
def copy(x)
  y = x.dup
  puts "dup"
  z = x.clone
  puts "clone"
  [y, z]
end
page = Page.new
copy(page)
class Page
  def initialize_copy(o)
    puts "initialize_copy"
    @log = o.log + ["copied"]
  end
end
copy(page).each { |c| p c.log }
p copy(7), copy("text")
