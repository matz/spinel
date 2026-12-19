module Front
  def foo = :front
end
class Service
  def self.foo = :own
  class << self
    undef_method :foo
    prepend Front
  end
end
chain = [1].lazy.map do |x|
  class << Service
    alias saved foo
  end
  :completed
end
p chain.force
p Service.saved
