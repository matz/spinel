# a define_method in a define_singleton_method's block that replaces an
# attr_accessor reader on the class, run for a subclass
class Base
  attr_accessor :per_page
  def initialize
    @per_page = 25
  end
  define_singleton_method(:install) { define_method(:per_page) { 7 } }
end
class Items < Base
  install
end
p Base.new.per_page, Items.new.per_page
