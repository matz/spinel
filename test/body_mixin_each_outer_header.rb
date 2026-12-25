# a compact header's first name is found from where the header is written
module Root; end
module Inner; def who = :top; end
module Unrelated
  module Root::Inner; def who = :root; end
end
module Root
  LIST = [Inner].freeze
end
class K
  Root::LIST.each { |m| include m }
end
p K.new.who
