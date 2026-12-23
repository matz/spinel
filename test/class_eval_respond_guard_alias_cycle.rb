# A name assigned from itself in many modules is followed once
class S
  def q = 1
end
module M1; S = ::S; end
module M2; S = ::S; end
module M3; S = ::S; end
module M4; S = ::S; end
module M5; S = ::S; end
module M6; S = ::S; end
module M7; S = ::S; end
module M8; S = ::S; end
module M9; S = ::S; end
module M10; S = ::S; end
module M11; S = ::S; end
module M12; S = ::S; end
module M13; S = ::S; end
module M14; S = ::S; end
module M15; S = ::S; end
module M16; S = ::S; end
class B < String
  %w[upcase chomp].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = "x"
      RUBY
    end
  end
end
p B.instance_methods(false).sort
