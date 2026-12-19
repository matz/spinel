class Service
  def self.foo = :own
  def self.saved = :original
end
remove = proc do
  class << Service
    undef_method :foo
  end
  :removed
end
chain = [1].lazy.map do |x|
  class << Service
    alias saved foo
  end
  :completed
end
p Service.saved
p chain.force
p Service.saved
p remove.call
begin
  p chain.force
rescue NameError => e
  p e.name
end
p Service.saved
