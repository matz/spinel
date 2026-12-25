# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module A; def who = :a; end
module B; def who = :b; end
class Object; define_method(:freeze) { reverse }; end
LIST = [A, B].freeze
class K
  LIST.each { |m| include m }
end
p K.new.who
