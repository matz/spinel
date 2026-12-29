# a nested definer compiles when an attr accessor of the same name lives
# on the opposite side, or when the class defines the writer and the
# definer adds the reader
class BaseA
  class << self
    attr_accessor :per_page
  end
  self.per_page = 25
  define_singleton_method(:install) { define_method(:per_page) { 7 } }
end
class SubA < BaseA
  install
end

class BaseB
  attr_accessor :per_page
  def initialize
    @per_page = 25
  end
  define_singleton_method(:install) { define_singleton_method(:per_page) { 7 } }
end
class SubB < BaseB
  install
end

class BaseC
  attr_writer :per_page
  define_singleton_method(:install) { define_method(:per_page) { 7 } }
end
class SubC < BaseC
  install
end

p BaseA.per_page, SubA.new.per_page
p BaseB.new.per_page, SubB.per_page
p SubC.new.per_page
