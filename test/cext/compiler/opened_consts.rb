# frozen_string_literal: true
# The program opens Opened before its C extension adds to it.
module Opened
end
require_relative 'opened_consts'

p defined?(Opened::Error)
p defined?(Opened::LIMIT)
p defined?(Opened::Inner::DEPTH)
p defined?(Opened::Missing)
p defined?(Opened::Child::WIDTH)
p defined?(Opened::Holder::TONE)
p defined?(Opened::Child::Missing)
p defined?(OPENED_TOKEN)
p Opened::Error.superclass
p Opened::LIMIT + Opened::Inner::DEPTH
p Opened::Child::WIDTH + Opened::Holder::TONE
p OPENED_TOKEN
x = Opened
p defined?(x::Error)
