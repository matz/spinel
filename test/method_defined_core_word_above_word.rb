# method_defined? of a method two reopened core modules give a visibility
# word: the nearer one's word is the answer, asked in a hook as well as by
# the class's own name.

module Plus; def plus = "plus"; end
module Guard
  def self.included(base)
    p base.method_defined?(:min_by), base.public_method_defined?(:min_by), base.private_method_defined?(:min_by)
    base.include Plus unless base.method_defined?(:min_by)
  end
end
module Enumerable; private :min_by; end
class Array; public :min_by; end
class Row < Array; include Guard; end
p Array.method_defined?(:min_by), Row.method_defined?(:min_by)
p Row.new.respond_to?(:plus)
begin
  Row.new.plus
rescue NoMethodError
  puts "no plus"
end
[Array, Row].each { |k| p [k, k.method_defined?(:min_by), k.private_method_defined?(:min_by)] }
