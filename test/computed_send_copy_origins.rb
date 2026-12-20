class OnlyDup
  def initialize_clone(source)
    proc {}.ruby2_keywords
  end

  def initialize_dup(source)
    puts :dup
  end
end

name = "du" + "p"
copy = name
name = copy
o = OnlyDup.new
p o.send(name).equal?(o)
