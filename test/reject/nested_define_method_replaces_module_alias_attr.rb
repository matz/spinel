# a nested define_method that replaces an alias of an attr_accessor defined
# in an included module
module M
  attr_accessor :per_page
  alias page_size per_page
end
class Base
  include M
  def initialize
    @per_page = 25
  end
  define_singleton_method(:install) { define_method(:page_size) { 7 } }
end
class Items < Base
  install
end
p Base.new.page_size, Items.new.page_size
