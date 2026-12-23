class Status; end
module Ns; class Status; end; end
Ns::Status.const_set(:YY, 2)
p((Status::YY rescue "NE2"))
p Ns::Status::YY
p Status.constants, Ns::Status.constants
