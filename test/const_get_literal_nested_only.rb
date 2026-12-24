module R
  class Only; def hi = "R"; end
  def self.f
    Object.const_get(:Only).new.hi
  rescue NameError => e
    "NameError"
  end
end
puts R.f
