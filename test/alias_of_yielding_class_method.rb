# An alias of a class method that yields, run as a proc form: by a Method
# object, send, or a call in a block's body.
class Base
  class << self
    def me = block_given? ? yield : 1
    alias al me
    alias_method :am, :me

    def twice
      yield + yield
    end
    alias tw twice
  end
end

class One < Base
end

p Base.al, Base.al { 2 }
p Base.method(:al).call, Base.method(:al).call { 3 }
p Base.method(:am).call, One.method(:al).call
p [1].map { Base.al { 4 } }, [1].map { One.am }
p Base.send(:al), One.public_send(:am) { 5 }
p Base.method(:tw).call { "a" }, Base.tw { 2 }
