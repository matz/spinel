# a nested define_method on a base class whose subclass declares an
# attr_accessor of the same name before calling the definer
class Base
  define_singleton_method(:install) { define_method(:per_page) { 7 } }
end
class Items < Base
  attr_accessor :per_page
  def initialize
    @per_page = 25
  end
  install
end
p Items.new.per_page
