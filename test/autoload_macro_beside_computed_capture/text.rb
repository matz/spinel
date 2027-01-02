module Text
  def self.string(value)
    case value
    when nil, true, false then raise TypeError, "no implicit conversion of #{value.inspect} into String"
    end
    def ==(other)
    end
    raise LoadError, "library #{const} -- #{const.to_s.downcase}"
  end
end
