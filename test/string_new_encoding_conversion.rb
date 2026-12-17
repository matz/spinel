# The encoding argument is the only implicit call of to_str.
class EncodingName
  def to_str
    puts :called
    "UTF-8"
  end
end
p String.new("a", encoding: EncodingName.new)
