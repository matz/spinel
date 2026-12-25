# spinel: reject-define-method-name
# An object the class's state holds is put into a String: its to_s appends to
# the class's state by the class's name, and Ruby defines title_b.
class Page
  def to_s
    Base.list << :b if Base.list.size < 3
    "page"
  end
end
module Macros
  def make
    define_method(@list.size > 1 ? "title_b" : "title_a") { 1 }
  end
end
class Base
  extend Macros
  def self.list = @list
  @list = [:a]
  @page = Page.new
  puts "#{@page}"
  make
end
p Base.instance_methods(false).sort
