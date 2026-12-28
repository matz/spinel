# A visibility word of a String, Array or Hash subclass on a method the builtin gives it: a call with a receiver is
# refused, a call on self runs, and respond_to? answers by the word
def told
  p yield
rescue NoMethodError => e
  puts e.message
end

class Word < String
  private :upcase, :<<, :size
  protected :downcase
  def up = upcase
  def sz = self.size
  def low(other) = other.downcase
end
class Open < Word; public :size; end
class List < Array
  private :size, :first, :map, :[]
  def head = first
end
class Table < Hash; private :keys, :each; end

told { Word.new("a").upcase }
told { Word.new("a")&.upcase }
told { Word.new("a") << "b" }
told { Word.new("A").downcase }
told { Word.new("A").low(Word.new("B")) }
told { Word.new("a").capitalize }
told { Word.new("abc").up }
told { Word.new("abc").sz }
told { Word.new("abc").send(:upcase) }
told { Word.new("abc").public_send(:upcase) }
told { Open.new("abc").size }
told { Open.new("abc").upcase }
told { List.new([1, 2]).size }
told { List.new([1, 2]).map { |x| x + 1 } }
told { List.new([1, 2])[0] }
told { List.new([1, 2]).first }
told { List.new([1, 2]).head }
told { List.new([1, 2]).last }
told { Table.new.keys }
told { Table.new.each { |k, v| p k } }
told { Table.new.values }
begin
  Word.new("x").upcase
rescue NoMethodError => e
  p e.name, e.receiver
end
w = Word.new("a")
p w.respond_to?(:upcase), w.respond_to?(:upcase, true), w.respond_to?(:downcase), w.respond_to?(:capitalize)
p List.new.respond_to?(:first), Open.new("a").respond_to?(:size), Table.new.respond_to?(:keys)
