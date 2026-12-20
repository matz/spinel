# A class or module whose header sits in a block or a lambda exists only
# once the block has run: defined? and const_defined? ask whether it has.

-> { class InLambda; end }
p defined?(InLambda)
p Object.const_defined?(:InLambda)

0.times { class InZeroTimes; end }
p defined?(InZeroTimes)

[].each { module InEmptyEach; end }
p defined?(InEmptyEach)

later = -> { module MadeLater; end }
p defined?(MadeLater)
later.call
p defined?(MadeLater)

[1].each { class InEach; end }
p defined?(InEach)
p Object.const_defined?(:InEach)

2.times { class Twice; end }
p defined?(Twice)

class K; end if ARGV.size > 5
p defined?(K)
