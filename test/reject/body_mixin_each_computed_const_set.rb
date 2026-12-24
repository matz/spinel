# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module A; def who = :a; end
module B; def who = :b; end
LIST = [A].freeze
Object.send(:remove_const, :LIST) if ARGV.any?
Object.const_set(ARGV.empty? ? :LIST : :X, [B].freeze)
class K
  LIST.each { |m| include m }
end
p K.new.who
