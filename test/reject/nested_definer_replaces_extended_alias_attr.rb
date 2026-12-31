# a nested define_singleton_method that replaces an alias of an attr_accessor
# extended onto an ancestor class
module M
  attr_accessor :per_page
end
class Grand
  extend M
  self.per_page = 25
end
class Base < Grand
  class << self
    alias page_size per_page
  end
  define_singleton_method(:install) { define_singleton_method(:page_size) { 7 } }
end
class Items < Base
  install
end
p Base.page_size, Items.page_size
