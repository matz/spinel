# A `when`, `in`, grep or class-value test calls the pattern's own `===`
# even when that method takes a rest, a keyword or an optional parameter
# before a required one.

class KW; def ===(x, k: 1) = x == k; end
class Rst; def ===(*a) = a.size == 1 && a[0] == 2; end
class Opt; def ===(x, y = :d, *r) = (puts "called #{x.inspect} #{y.inspect}"; x == 1); end
class OptReq; def ===(a = 5, b) = b == 1; end
class KR; def ===(x, **o) = o.empty? && x == 1; end
class RK; def ===(x, k:) = true; end
class Iv; def initialize = @d = 5; def ===(x, y = @d) = x == y; end
class Yl; def ===(x, *r) = block_given?; end
class EqOnly; def ==(o, *r) = o == 4; end
class Sub < KW; def ===(x, *r) = r.empty? && x == 2; end
module Pre; def ===(x, *r) = x == 9; end
class Pp; def ===(x) = false; prepend Pre; end
class Pv; private def ===(x, *r) = true; end

class CK; def self.===(x, k: 1) = x == k; end
class CR; def self.===(*a) = a[0] == 2; end
class CRS < CR; end
module EM; def ===(x, *r) = x == 7; end
class CE; extend EM; end
class CY; def self.===(x, *r) = block_given?; end
class CSelf; def self.===(x, *r) = self == CSelf; end

k = KW.new; r = Rst.new; o = Opt.new
p [:kw, [1, 2].map { |v| case v when k then :y else :n end }]
p [:kw_str, (case "s" when k then :y else :n end)]
p [:rest, [1, 2].map { |v| case v when r then :y else :n end }]
p [:rest_float, (case 2.0 when r then :y else :n end)]
p [:opt_rest, [1, 2].map { |v| case v when o then :y else :n end }]
p [:opt_req, (case 1 when OptReq.new then :y else :n end)]
p [:kwrest, (case 1 when KR.new then :y else :n end)]
p [:req_kw, ((case 1 when RK.new then :y else :n end) rescue $!.class)]
p [:ivar_default, (case 5 when Iv.new then :y else :n end)]
p [:yields, (case 1 when Yl.new then :y else :n end)]
p [:eq_only, (case 4 when EqOnly.new then :y else :n end)]
p [:sub, (case 2 when Sub.new then :y else :n end)]
z = ARGV.empty? ? Sub.new : KW.new
p [:sub_or_base, (case 2 when z then :y else :n end)]
p [:prepend, (case 9 when Pp.new then :y else :n end)]
p [:private, (case 2 when Pv.new then :y else :n end)]
nn = ARGV.empty? ? nil : KW.new
p [:nil_pattern, (case 1 when nn then :y else :n end)]
arr = [k]
p [:splat, (case 1 when *arr then :y else :n end)]
p [:pin, (case 1
          in ^k then :y
          else :n
          end)]
p [:grep, [1, 2, 3].grep(k), [1, 2, 3].grep(r)]

p [:cls_kw, (case 1 when CK then :y else :n end)]
p [:cls_rest, [1, 2, "x"].map { |v| case v when CR then :y else :n end }]
p [:cls_sub, (case 2 when CRS then :y else :n end)]
kl = ARGV.empty? ? CK : CR
p [:cls_value, (case 1 when kl then :y else :n end)]
p [:cls_extend, (case 7 when CE then :y else :n end)]
p [:cls_yields, (case 1 when CY then :y else :n end)]
p [:cls_self, (case 1 when CSelf then :y else :n end)]
p [:cls_in, (case 2
             in CR then :y
             else :n
             end)]
p [:cls_in_array, (case [2]
                   in [CR] then :y
                   else :n
                   end)]
p [:cls_grep, [1, 2, "x"].grep(CR), [1, 2].grep_v(CK)]
p [:written, k === 1, r === 2, CK === 1, CR === 2]

# A value object (a small class Spinel may keep by value) with a plain ===
class W2; def initialize(n) = @n = n; def ===(x) = x == @n; end
p [:value_object, (case 3 when W2.new(3) then :y else :n end), W2.new(3) === 3]

# A keyword shape in a pin, and a class's own self.=== whose first parameter is optional
p [:pin_kw, (case 1
             in ^k then :y
             else :n
             end)]
class CO; def self.===(x = 1, *rest, flag: true) = x == 42; end
p [:cls_opt_first, (case 42 when CO then :y else :n end)]
class CG; def self.===(*a) = block_given? ? :b : a[0] == 1; end
p [:cls_grep_yields, [1, 2].grep(CG)]
# a rest-first self.=== that writes through the subject
class RestWrite; def self.===(*r) = (r[0] << "s"; true); end
rw = [1]
case rw
when RestWrite then p rw
end
# a pin inside an array pattern tests an element that may be nil
class PinKw; def ===(x, flag: true) = !x.nil? && flag; end
pk = PinKw.new
pv = ARGV.empty? ? [nil] : [1]
p(case pv
  in [^pk] then :pin
  in _ then :other
  end)
