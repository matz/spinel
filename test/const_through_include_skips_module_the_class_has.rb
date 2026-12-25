# A module an included module brings is not inserted again where the class
# has it already: the lookup meets it where the class put it first.
module M1; Y = 10; end
module M2; begin; rescue StandardError; include M1; end; Y = 20; end
module M3; while ARGV.size > 99 do include M2; break end; include M1; end
class K; include M1; include M2; include M3; end
p K::Y

module N1; Y = 10; end
module N2; Y = 20; end
module N3; while ARGV.size > 99 do include N2; break end; include N1; end
class J; include N1; include N2; include N3; end
p J::Y

module P3; include M1; end
module P4; include M2; end
class K1; include P3; end
class K2; include P3; include M1; end
class K3; include M2; include P3; end
class Base; include M1; end
class K4 < Base; include M2; include P3; end
class K5; include M1; include P4; include P3; end
module P5; Y = 50; include M1; end
class K7; include M1; include P5; end
p K1::Y, K2::Y, K3::Y, K4::Y, K5::Y, K7::Y
p P3::Y, P4::Y
