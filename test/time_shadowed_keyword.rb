# a class of the program's named Time takes its own keywords
module M
  class Time
    def self.now(foo:) = foo
  end
  p Time.now(foo: 5)
end
