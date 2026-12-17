class Factory
  def self.build = 1
end
class << Factory
  def self.undef_method(*names)
    p names
  end
  undef_method :build, "absent"
end
p Factory.build

# A method on the class itself does not override the singleton's call.
class Other
  def self.build = 2
  def self.undef_method(*names) = p(names)
end
begin
  class << Other
    undef_method :build, :absent
  end
rescue NameError => e
  p e.name
end
p Other.respond_to?(:build)
