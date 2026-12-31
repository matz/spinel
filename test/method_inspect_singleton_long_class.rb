# Singleton Method#inspect on a receiver whose class name exceeds 138 bytes
# must not truncate the class name or ":0x...>" suffix in sp_bm_desc_tpl.
def clean(s) = s.sub(/ \S+:\d+>/, ">")

module AlphaBetaGammaDeltaEpsilon
  module ZetaEtaThetaIotaKappaLambda
    module MuNuXiOmicronPiRhoSigmaTau
      module UpsilonPhiChiPsiOmegaAlphaBeta
        class SingletonReceiverMidPath; end
        o1 = SingletonReceiverMidPath.new
        def o1.sg(a) = a
        s1 = o1.method(:sg).inspect
        puts clean(s1).gsub(/0x\h+/, "0xX")
        p s1.include?(o1.inspect)

        module GammaDeltaEpsilonZetaEtaTheta
          class SingletonReceiverLongPath; end
          o2 = SingletonReceiverLongPath.new
          def o2.sg(a) = a
          s2 = o2.method(:sg).inspect
          puts clean(s2).gsub(/0x\h+/, "0xX")
          p s2.include?(o2.inspect)
        end
      end
    end
  end
end
