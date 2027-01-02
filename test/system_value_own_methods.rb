# a bare system with a value or a splat where the program has one of its own
module M
  def self.system(a, b) = [:own, a, b]
  def self.run(v) = system("echo", v)
  def self.all(*a) = system(*a)
  def run(v) = system("test", "1", "=", v)
end
class Base
  def self.system(*a) = [:base, a]
end
class Below < Base
  def self.run(v) = system("echo", v)
  class << self
    def go(v) = system("echo", v)
  end
  IN_BODY = system("echo", "x".dup)
end
class Other
  include M
  def self.run(*a) = system(*a)
end
p M.run("x"), M.all("a", "b"), Below.run("y"), Below.go("z"), Below::IN_BODY
p Other.new.run("1"), Other.run("test", "1", "=", "2")
p Other.run("test", "-d", ".", { chdir: "/" })
