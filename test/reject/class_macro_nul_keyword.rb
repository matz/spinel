# A keyword with a NUL in its name is no name the run of a class body's macro can carry: the macro is not
# expanded, rather than given a Hash of the name up to the NUL.
class Base
  def self.option(name, opts)
    define_method(name) { opts }
  end
  def self.rest(name, **opts)
    define_method(name) { opts }
  end
end
class Post < Base
  option :title, "a\0b": 1
  rest :body, "c\0d": 2
end
p Post.new.title, Post.new.body
