class SafeBuf < String
  def gsub(*, **, &block)
    if block
      to_str.gsub(*, **) { |*params| block.call(*params) }
    else
      to_str.gsub(*, **)
    end
  end

  def sub(*args, **kw, &block)
    to_str.sub(*args, **kw, &block)
  end

  def gsub!(*args, &block)
    @touched = true
    super
  end

  def touched? = @touched == true
end

b = SafeBuf.new("hello world")
p b.gsub("o") { |x| x.upcase }
p b.gsub("o", "0")
p b.gsub(/l+/) { |m| m.size.to_s }
p b.sub("o") { |x| x.upcase }
p b.sub("o", "0")
p b.gsub("o").class
p b.gsub("o").to_a
p b.gsub("o").next
p b.gsub("l").size
p b.gsub("o") { |x| x.upcase }.class
p b.gsub!("o", "0")
p b.touched?
p b
