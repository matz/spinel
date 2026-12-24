module M
  def self.included(b); puts b.name.inspect; end
end
K = Class.new do
  include M
end
