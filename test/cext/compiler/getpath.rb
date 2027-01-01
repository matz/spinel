require_relative "getpath"

class PathText
  def to_str = "from to_str"
end
class PathObject
  def to_path = "from to_path"
  def to_str = "ignored"
end
class NestedPath
  def to_path = PathText.new
end
class WrongPath
  def to_path = 3
end

["a/b", PathObject.new, PathText.new, NestedPath.new, WrongPath.new, 5, nil, "a\0b"].each do |value|
  p [GetPath.path(value), GetPath.convert(value)]
rescue ArgumentError, TypeError => e
  p [e.class, e.message]
end

class PrivatePath
  private
  def to_path = "private"
end
p GetPath.path(PrivatePath.new)
source = +"abc"
path = GetPath.path(source)
p [source.equal?(path), source.frozen?, path.frozen?, GetPath.path(path).equal?(path)]
