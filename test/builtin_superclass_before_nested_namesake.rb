# A namespace's own StandardError or String, opened after a body of the
# namespace read the builtin: the earlier read is the builtin. It was keyed to
# the class the later header makes, and raised NameError.
module Lang
  class I18n
    class Missing < StandardError
    end

    def go = raise(Missing, "no such key")
  end

  class Name < String
    def hi = "hi #{self}"
  end

  HELD = StandardError
end

module Lang
  class Error < ::StandardError
  end

  class StandardError < Error
  end

  class String
  end

  class Late < StandardError
  end
end

begin
  Lang::I18n.new.go
rescue => e
  p e.class, e.message, e.class.superclass
end
p Lang::Name.new("a").hi, Lang::Name.superclass
p Lang::HELD, Lang::Late.superclass, Lang::Late.ancestors.include?(Lang::Error)
