# a define_singleton_method in a define_singleton_method's block that replaces
# a singleton attr_accessor reader on the class, run for a subclass
class Base
  class << self
    attr_accessor :per_page
  end
  self.per_page = 25
  define_singleton_method(:install) { define_singleton_method(:per_page) { 7 } }
end
class Items < Base
  install
end
p Base.per_page, Items.per_page
