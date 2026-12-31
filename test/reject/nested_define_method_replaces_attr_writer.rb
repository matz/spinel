# a define_method in a define_singleton_method's block that replaces an
# attr_accessor writer on the class, run for a subclass
class Base
  attr_accessor :per_page
  define_singleton_method(:install) { define_method(:per_page=) { |v| @per_page = v * 2 } }
end
class Items < Base
  install
end
b = Base.new
b.per_page = 3
i = Items.new
i.per_page = 3
p b.per_page, i.per_page
