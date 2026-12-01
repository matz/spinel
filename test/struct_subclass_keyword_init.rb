# Subclasses of a Struct inherit its keyword_init setting (true, false, or nil):
# keyword_init?, inspect suffix, positional vs keyword .new, and Class.new(K).
K = Struct.new(:a, :b, keyword_init: true)
class QQ < K; end
class QQQ < QQ; end
A = Class.new(K)
anon = Class.new(K)

Kf = Struct.new(:a, :b, keyword_init: false)
class QQf < Kf; end

Kp = Struct.new(:a, :b)
class QQp < Kp; end

p [:K, K.keyword_init?, K.inspect]
p [:QQ, QQ.keyword_init?, QQ.inspect]
p [:QQQ, QQQ.keyword_init?, QQQ.inspect]
p [:A, A.keyword_init?, A.inspect]
p [:anon, anon.keyword_init?, anon.inspect.end_with?("(keyword_init: true)")]

p [:QQ_kw, QQ.new(a: 1, b: 2).to_h, QQ.members]
p [:QQQ_kw, QQQ.new(a: 10, b: 20).to_h]
p [:QQ_pos, (begin; QQ.new(1, 2); rescue ArgumentError => e; [:arg_err, e.message]; end)]
p [:QQQ_pos, (begin; QQQ.new(1, 2); rescue ArgumentError => e; [:arg_err, e.message]; end)]
p [:A_kw, A.new(a: 3, b: 4).to_h]
p [:A_pos, (begin; A.new(3, 4); rescue ArgumentError => e; [:arg_err, e.message]; end)]

p [:QQf, QQf.keyword_init?, QQf.inspect]
p [:QQf_pos, QQf.new(1, 2).to_h]
p [:QQf_kw, QQf.new(a: 1).to_h]

p [:QQp, QQp.keyword_init?, QQp.inspect]
p [:QQp_pos, QQp.new(1, 2).to_h]
p [:QQp_kw, QQp.new(a: 1, b: 2).to_h]
