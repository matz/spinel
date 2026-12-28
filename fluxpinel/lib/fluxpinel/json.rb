# json.rb -- #to_json on the core classes and on Object, as the generator
# of the json library of CRuby defines them.
#
# spinel's json package does not define these methods: AOT rewrites
# `x.to_json` to a call of JSON.__to_json_call (desugar_json_state_to_json,
# src/analyze_desugar.c). Fluxpinel loads this file after the package
# (src/load.c). As in json, each class includes a module of
# JSON::Ext::Generator::GeneratorMethods, so a module the program includes
# later comes first and its super reaches these methods. Each method takes
# a State, a Hash of options or nothing, as json's does, and writes the
# value with the State walk of the package, an instance of a subclass of
# Hash, Array or String included. Object#to_json writes to_s as a JSON
# String.
module JSON
  module Ext
    module Generator
      module GeneratorMethods
        module Core # :nodoc:
          def to_json(*args, **kw)
            args += [kw] unless kw.empty?
            raise ArgumentError, "wrong number of arguments (given #{args.size}, expected 0..1)" if args.size > 1
            state = JSON::State.from_state(args[0])
            out = +""
            depth = state.depth
            begin
              # (the value's own form, as json's generator method writes
              # it: a subclass's #to_json that calls super is not asked
              # again)
              if is_a?(::Hash)
                state.__send__(:__hash, self, out)
              elsif is_a?(::Array)
                state.__send__(:__array, self, out)
              elsif is_a?(::String)
                out << JSON.__escape(self, state.__send__(:__esc))
              else
                state.__emit(self, out)
              end
            ensure
              state.depth = depth
            end
            out
          end
        end

        module Object
          def to_json(*args, **kw)
            args += [kw] unless kw.empty?
            raise ArgumentError, "wrong number of arguments (given #{args.size}, expected 0..1)" if args.size > 1
            state = JSON::State.from_state(args[0])
            s = to_s
            unless ::String === s
              type_name = if nil.equal?(s)
                            "nil"
                          elsif true.equal?(s)
                            "true"
                          elsif false.equal?(s)
                            "false"
                          else
                            ::Kernel.instance_method(:class).bind_call(s)
                          end
              raise TypeError, "wrong argument type #{type_name} (expected String)"
            end
            JSON.__escape(s, state.__send__(:__esc))
          end
        end

        module Hash; include Core; end
        module Array; include Core; end
        module String; include Core; end
        module Integer; include Core; end
        module Float; include Core; end
        module NilClass; include Core; end
        module TrueClass; include Core; end
        module FalseClass; include Core; end
      end
    end
  end
end

::Object.include(JSON::Ext::Generator::GeneratorMethods::Object)
::Hash.include(JSON::Ext::Generator::GeneratorMethods::Hash)
::Array.include(JSON::Ext::Generator::GeneratorMethods::Array)
::String.include(JSON::Ext::Generator::GeneratorMethods::String)
::Integer.include(JSON::Ext::Generator::GeneratorMethods::Integer)
::Float.include(JSON::Ext::Generator::GeneratorMethods::Float)
::NilClass.include(JSON::Ext::Generator::GeneratorMethods::NilClass)
::TrueClass.include(JSON::Ext::Generator::GeneratorMethods::TrueClass)
::FalseClass.include(JSON::Ext::Generator::GeneratorMethods::FalseClass)
