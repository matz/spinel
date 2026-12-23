# A top-level constant alias of a program-defined class (e.g.
# `HashWithIndifferentAccess = ActiveSupport::HashWithIndifferentAccess`)
# is not an alias of String: reopening or prepending it with folded-op
# names keeps RUBY_ENGINE == "ruby" guards folded.
module NS
  class Box < Hash
    def include?(k)
      key?(k.to_s)
    end
  end
end

Box = NS::Box
BoxAlias = Box

module Mark
  def marked?
    true
  end
end

class Box
  def empty?
    size == 0
  end
end
BoxAlias.prepend(Mark)

class Array
  if RUBY_ENGINE == "ruby"
    alias_method :blank?, :empty?
  else
    EMPTY_FOR_BLANK = [].freeze
    private_constant :EMPTY_FOR_BLANK

    def blank?
      EMPTY_FOR_BLANK.eql?(self)
    end
  end
end

class Hash
  if RUBY_ENGINE == "ruby"
    alias_method :blank?, :empty?
  else
    EMPTY_FOR_BLANK = {}.freeze
    private_constant :EMPTY_FOR_BLANK

    def blank?
      EMPTY_FOR_BLANK.eql?(self)
    end
  end
end

b = Box.new
b["a"] = 1
p b.include?(:a), b.empty?, b.marked?
p [].blank?, [1].blank?, {}.blank?, { a: 1 }.blank?
