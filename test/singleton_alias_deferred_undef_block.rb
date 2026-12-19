class Service
  def self.foo = :own
end
remove = [1].lazy.map do |x|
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
p remove.force
begin
  p chain.force
rescue NameError => e
  p e.name
end
