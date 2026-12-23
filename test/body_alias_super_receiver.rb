class Root
  def self.read = self
end
class Base < Root
  class << self
    def read = :base
    def install
      alias copied read
    end
  end
end
class Left < Base
end
class Right < Base
end
Base.install
before = [Left.method(:copied), Right.method(:copied)]
class Base
  def self.read = :new
end
Base.install
before.each do |m|
  s = m.super_method
  p m.receiver, s.receiver, s.call
end
