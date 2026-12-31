# Fluxpinel.eval_with_block (FxKernel.yielded of test/kernel/app.rb): the
# code has the block that the kernel gives as the block of its place. A
# yield of the code calls it, and block_given? tells it. Only make
# test-host runs this file.

p FxKernel.yielded("yield 1") { |x| x + 1 }
p FxKernel.yielded("yield 1, k: 2") { |x, k: 0| [x, k] }
p FxKernel.yielded("[1, 2].map { |i| yield i }") { |i| next i * 2 }
p FxKernel.yielded("block_given?") { 1 }
p FxKernel.yielded("block_given?")
# an eval of the code with its binding has the block too
p FxKernel.yielded("eval('yield 3', binding)") { |x| x * 3 }
begin
  FxKernel.yielded("yield")
rescue LocalJumpError => e
  puts e.message
end
