# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module H1
  def self.included(b)
    b.flag ||= 1
  end
end
module H2; end
class K
  class << self; attr_accessor :flag; end
  M = [H1, H2].freeze
  M.each { |m| include m }
end
