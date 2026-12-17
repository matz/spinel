require "socket"
p Socket.const_defined?(:EAI_AGAIN)
p defined?(Socket::EAI_NONAME)
p %i[EAI_BADFLAGS EAI_FAIL EAI_FAMILY EAI_MEMORY EAI_NONAME EAI_SERVICE EAI_SOCKTYPE].map { |name| Socket.const_defined?(name, false) }
p Socket::EAI_BADFLAGS.is_a?(Integer)
p Socket::Constants::EAI_AGAIN == Socket::EAI_AGAIN
