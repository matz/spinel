# A super in a method of a `class X < Struct` base, run on the Struct that
# X.new makes: CRuby reaches Struct#to_h.
class Opts < Struct
  def to_h
    super
  end
end

class ReqOpts < Opts.new(:timeout, :proxy); end
p ReqOpts.new(5).to_h
