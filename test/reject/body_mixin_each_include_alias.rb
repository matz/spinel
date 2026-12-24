# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module A; def who = :a; end
class Module; alias_method :include, :extend; end
LIST = [A].freeze
class K
  LIST.each { |m| include m }
end
p K.respond_to?(:who)
