# A rooted path with more than 32 components and over 512 bytes.
module Namespace0000000; module Namespace0000001; module Namespace0000002
  module Namespace0000003; module Namespace0000004; module Namespace0000005
    module Namespace0000006; module Namespace0000007; module Namespace0000008
      module Namespace0000009; module Namespace0000010; module Namespace0000011
        module Namespace0000012; module Namespace0000013; module Namespace0000014
          module Namespace0000015; module Namespace0000016; module Namespace0000017
            module Namespace0000018; module Namespace0000019; module Namespace0000020
              module Namespace0000021; module Namespace0000022; module Namespace0000023
                module Namespace0000024; module Namespace0000025; module Namespace0000026
                  module Namespace0000027; module Namespace0000028; module Namespace0000029
                    module Namespace0000030; module Namespace0000031; module Namespace0000032
                      def marker = :extended
                    end; end; end
                  end; end; end
                end; end; end
              end; end; end
            end; end; end
          end; end; end
        end; end; end
      end; end; end
    end; end; end
  end; end; end
end; end; end

h = {}
h.extend(::Namespace0000000::Namespace0000001::Namespace0000002::Namespace0000003::Namespace0000004::Namespace0000005::Namespace0000006::Namespace0000007::Namespace0000008::Namespace0000009::Namespace0000010::Namespace0000011::Namespace0000012::Namespace0000013::Namespace0000014::Namespace0000015::Namespace0000016::Namespace0000017::Namespace0000018::Namespace0000019::Namespace0000020::Namespace0000021::Namespace0000022::Namespace0000023::Namespace0000024::Namespace0000025::Namespace0000026::Namespace0000027::Namespace0000028::Namespace0000029::Namespace0000030::Namespace0000031::Namespace0000032)
p h.marker
