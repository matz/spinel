# A script opens again a class of the kernel that is in a module
# (test/kernel/app.rb). The kernel names such a class by its full name,
# and it is no constant of the module in a table of the interpreter. The
# body reopens the class of the kernel, and a bare name in a body of the
# module finds another class of the kernel. Only make test-host runs this
# file, and CRuby requires the kernel for its answer.

module FxKernel
  class Keeper
    def self.tag = :keeper
  end

  class Opener
    def self.go = [Keeper.tag, Keeper.equal?(FxKernel::Keeper), Counter.new("in").name]
  end

  MARK = Keeper.tag
end

p FxKernel::Opener.go
# the class of the body is the one of the kernel
k = FxKernel::Keeper.new
p k.class, k.keep { |n| n * 3 }.fire(2), FxKernel::Keeper.tag
p FxKernel::MARK
