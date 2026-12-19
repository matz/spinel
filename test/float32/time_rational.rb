# spinel: not-cruby -- a Float is a C float here (SP_USE_FLOAT32, lib/sp_types.h): tools/float32_check.sh builds it
# A Rational or BigRational subsecond is not rounded to a float before its split
# (terms past a 32-bit Integer: apart from basics.rb, which runs on 32-bit targets too).
p Time.at(0, Rational(999999999999999, 10**16), :millisecond).nsec
p Time.utc(2000, 1, 1, 0, 0, Rational(59999999971 * 10**20, 10**29)).nsec
# ... nor on its way to Time.at, Time#+, a Time.utc microsecond or a Range of Times' step
b = Rational(59999999971 * 10**20, 10**29)
p Time.at(b).nsec, (Time.at(0) + b).nsec
p Time.utc(2000, 1, 1, 0, 0, 0, Rational(9999999999 * 10**20, 10**24)).nsec
r = [Time.at(0)..Time.at(1), 1][0]
n = [Rational(1, 10), 1.5][0]
p r.step(n).first(2)[1].nsec
# an Integer step past 2**24 seconds as it is
r2 = [Time.at(0)..Time.at(40000000), 1][0]
n2 = [16777217, 1.5][0]
p r2.step(n2).first(2)[1].to_i
