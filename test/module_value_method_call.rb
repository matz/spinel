module SomeModule
  def self.x = 42
end
m = SomeModule
p m.method(:x).call
