class Service
  def self.foo = :own
end

# The Proc's edit takes effect only at the call. A deferred alias can
# run on either side of it, even though neither block runs at load time.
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
p chain.force
p remove.call
begin
  p chain.force
rescue NameError => e
  p e.name
end
