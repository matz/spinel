# A method the program calls opens the singleton class of a parameter that
# holds one class or another: refused. (CRuby: true.)
class C; end
module H
  def self.helper(base)
    class << base
      attr_accessor :tags
    end
  end
end
H.helper([C, String][ARGV.size])
p C.respond_to?(:tags)
