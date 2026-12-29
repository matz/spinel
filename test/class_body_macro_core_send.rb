# A send of a written name on a core class changes a core method only where the
# name it sends does: a macro run after one is still followed.
class String
  def self.inherited(k) = (puts "sub:#{k}")
  def self.note(x) = puts("note:#{x}")
end

String.__send__(:note, 1)
Object.send(:name)
Symbol.public_send(:to_s)

class Base
  def self.args = (@args ||= {})

  def self.has_one(name, dependent: nil)
    unless dependent.nil? || dependent == :destroy
      raise ArgumentError, "unsupported dependent: #{dependent.inspect}"
    end
    args[name.to_s] = dependent
    define_method(name) { related(name.to_s) }
  end

  def related(n) = "related:#{n}"
end

class A < Base
  has_one :bio, dependent: :destroy
  has_one :pet
end

puts A.new.bio, A.new.pet
p A.args
