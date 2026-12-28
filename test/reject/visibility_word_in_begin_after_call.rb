# A visibility word in a `begin`, of a method that a call ahead of the word
# has run: the call answers in CRuby, and the later one raises.
class K
  def self.a = 1
end
p K.a
begin
  K.private_class_method(:a)
rescue NameError
  puts "no"
end
begin
  K.a
rescue NoMethodError => e
  puts e.message
end
