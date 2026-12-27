# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Root; module Inner; def who = :root; end; end
module Inner; def who = :top; end
module Unrelated
  module Root; module Inner; def who = :nested; end; end
  module Root::Inner; end
end
module Root
  LIST = [Inner].freeze
end
class K
  Root::LIST.each { |m| include m }
end
p K.new.who
