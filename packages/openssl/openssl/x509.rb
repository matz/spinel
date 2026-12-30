# OpenSSL::X509::Certificate -- a certificate is its DER, the way a key is its
# bytes (#9341). The spellings are CRuby's: new and load read PEM or DER, and
# to_der and to_pem write it back out.
#
# A certificate is also built here, as CRuby builds one: Certificate.new with
# no argument, the setters (version, serial, subject, issuer, not_before,
# not_after, public_key), then #sign with an EC or RSA key; and its fields
# are read back with the same names, from the DER, so a certificate that was
# loaded and one that was built answer alike. Its extensions are made by an
# ExtensionFactory; the rest of X509 this package does not define is CRuby's
# NoMethodError.
#
# The PEM is parsed once, in C, where it crosses the boundary, and nothing on
# the C side outlives the call: there is no X509 * to free and no handle to
# run out of. An abandoned certificate costs its bytes. A certificate that
# has not been signed yet cannot be encoded at all, so it is its fields until
# #sign makes its DER from them; a change to one that has a DER is made to the
# DER, which keeps its old signature until it is signed again, as in CRuby.
module OpenSSL
  module X509
    class CertificateError < OpenSSLError
    end

    # What X509::Store#add_cert and #verify raise (openssl.rb).
    class StoreError < OpenSSLError
    end

    class NameError < OpenSSLError
    end

    class ExtensionError < OpenSSLError
    end

    # An extension is its DER, as a certificate is, and its readers ask
    # libcrypto for the name and the printed value, as CRuby's do. One is read
    # from a certificate, made from a DER or by an ExtensionFactory; the
    # setters and the form of new that takes a name and a value are not here.
    class Extension
      # The DER kept is the extension encoded again, as CRuby's to_der gives
      # it, so bytes after the extension are not in it.
      def initialize(der)
        der = der.__send__(:to_der) if der.respond_to?(:to_der)
        @der = String.new(OpenSSL.send(:comparison_string, der)).b
        @der = read("e")
      end

      def oid = read("o")
      def value = read("v")
      def value_der = read("d")
      def critical? = read("c") == "1"
      def to_der = @der.dup

      def to_a = [oid, value, critical?]
      def to_h = { "oid" => oid, "value" => value, "critical" => critical? }

      def to_s
        str = oid + " = "
        str << "critical, " if critical?
        str << value.gsub("\n", ", ")
      end

      def ==(other)
        return false unless other.is_a?(Extension)
        to_der == other.to_der
      end

      private

      def read(code)
        out = Native.x509_ext_field(@der, code.ord)
        raise ExtensionError, Native.last_error if out.empty?
        out.byteslice(1, out.bytesize - 1)
      end
    end

    # Makes extensions from OpenSSL's configuration syntax, with a subject and
    # an issuer certificate for the values that are computed from them. The
    # certificates are read when an extension is made, so one not signed yet
    # serves, with the fields it has by then. CRuby's subject_request, crl and
    # config are not here.
    class ExtensionFactory
      attr_reader :issuer_certificate, :subject_certificate

      def initialize(issuer_cert = nil, subject_cert = nil)
        @issuer_certificate = nil
        @subject_certificate = nil
        self.issuer_certificate = issuer_cert unless issuer_cert.nil?
        self.subject_certificate = subject_cert unless subject_cert.nil?
      end

      def issuer_certificate=(cert)
        @issuer_certificate = Certificate.__check(cert)
      end

      def subject_certificate=(cert)
        @subject_certificate = Certificate.__check(cert)
      end

      def create_ext(oid, value, critical = false)
        oid = c_string(oid)
        value = c_string(value)
        value = "critical," + value if critical
        subject = @subject_certificate
        issuer = @issuer_certificate
        have = (subject ? 1 : 0) | (issuer ? 2 : 0)
        have |= 4 if subject && subject.equal?(issuer)
        der = Native.x509_ext_new(subject ? subject.__der : "", subject ? subject.__fields : "",
                                  issuer ? issuer.__der : "", issuer ? issuer.__fields : "",
                                  have, oid, value)
        raise ExtensionError, "#{oid} = #{value}#{Native.last_error}" if der.empty?
        Extension.new(der)
      end

      # The name, the value and whether it is critical; or one Array or Hash
      # of them, or one String, "name = critical, value".
      def create_extension(*args)
        if args.size > 1
          raise ArgumentError, "wrong number of arguments (given #{args.size}, expected 2..3)" if args.size > 3
          return create_ext(args[0], args[1], args[2])
        end
        arg = args[0]
        case arg
        when Array then create_ext_from_array(arg)
        when Hash then create_ext_from_hash(arg)
        when String then create_ext_from_string(arg)
        else raise TypeError, "wrong argument type #{arg.class} (expected String, Array or Hash)"
        end
      end

      def create_ext_from_array(ary)
        raise ExtensionError, "unexpected array form" if ary.size > 3
        create_ext(ary[0], ary[1], ary[2])
      end

      def create_ext_from_string(str)
        oid, value = str.split("=", 2)
        create_ext(oid.to_s.strip, value.to_s.strip)
      end

      def create_ext_from_hash(hash)
        create_ext(hash["oid"], hash["value"], hash["critical"])
      end

      private

      def c_string(value)
        str = OpenSSL.send(:comparison_string, value)
        raise ArgumentError, "string contains null byte" if str.include?("\0")
        "#{str}"
      end
    end

    # A distinguished name, which is its DER, as a certificate is: each entry
    # added is added to the DER in C, and to_s, to_a and the comparisons read
    # it back.
    class Name
      DEFAULT_OBJECT_TYPE = ASN1::UTF8STRING
      # The type an entry is given when none is named, by its field: CRuby's
      # template, UTF8STRING for any field not in it.
      OBJECT_TYPE_TEMPLATE = Hash.new(DEFAULT_OBJECT_TYPE).update(
        "C" => ASN1::PRINTABLESTRING,
        "countryName" => ASN1::PRINTABLESTRING,
        "serialNumber" => ASN1::PRINTABLESTRING,
        "dnQualifier" => ASN1::PRINTABLESTRING,
        "DC" => ASN1::IA5STRING,
        "domainComponent" => ASN1::IA5STRING,
        "emailAddress" => ASN1::IA5STRING
      )

      # "/CN=x/O=y", or "CN=x, O=y", as CRuby's parse_openssl reads it.
      def self.parse_openssl(str, template = OBJECT_TYPE_TEMPLATE)
        str = OpenSSL.send(:comparison_string, str)
        ary = if str.start_with?("/")
                str.byteslice(1, str.bytesize - 1).split("/").map { |i| i.split("=", 2) }
              else
                str.split(",").map { |i| i.strip.split("=", 2) }
              end
        new(ary, template)
      end

      def self.parse(str, template = OBJECT_TYPE_TEMPLATE) = parse_openssl(str, template)

      # No argument, an Array of [field, value] or [field, value, type], or
      # a name's DER.
      def initialize(name = nil, template = OBJECT_TYPE_TEMPLATE)
        @der = "\x30\x00".b
        if name.is_a?(Array)
          # an entry's own type, else the template's, else UTF8STRING, as
          # CRuby's: a template without the field does not mean add_entry's
          name.each do |e|
            type = e[2]
            type = template[e[0]] if type.nil?
            type = DEFAULT_OBJECT_TYPE if type.nil?
            add_entry(e[0], e[1], type)
          end
        elsif !name.nil?
          der = Native.x509_name_der(OpenSSL.send(:comparison_string, name))
          raise NameError, Native.last_error if der.empty?
          @der = der
        end
      end

      def add_entry(oid, value, type = nil)
        oid = OpenSSL.send(:comparison_string, oid)
        value = OpenSSL.send(:comparison_string, value)
        type = OBJECT_TYPE_TEMPLATE[oid] if type.nil?
        der = Native.x509_name_add(@der, oid, value, type)
        raise NameError, Native.last_error if der.empty?
        @der = der
        self
      end

      def to_s = Native.x509_name_oneline(@der)

      # [[short name, value, type], ...], as CRuby answers.
      def to_a
        blob = Native.x509_name_entries(@der)
        out = []
        at = 0
        while at < blob.bytesize
          parts = []
          3.times do
            len = blob.byteslice(at, 4).unpack1("N")
            parts << blob.byteslice(at + 4, len)
            at += 4 + len
          end
          out << [parts[0], parts[1], parts[2].to_i]
        end
        out
      end

      def to_der = @der.dup

      def cmp(other)
        raise TypeError, "wrong argument type #{other.class} (expected OpenSSL/X509/NAME)" unless other.is_a?(Name)
        Native.x509_name_cmp(@der, other.to_der)
      end

      def <=>(other)
        return nil unless other.is_a?(Name)
        cmp(other)
      end

      def ==(other)
        return false unless other.is_a?(Name)
        cmp(other) == 0
      end

      def eql?(other) = other.is_a?(Name) && cmp(other) == 0

      # X509_NAME_hash, 32 bits: format("%08x.0", name.hash) is the file name
      # c_rehash gives a certificate by its subject.
      def hash = Native.x509_name_hash(@der, 0)

      def hash_old = Native.x509_name_hash(@der, 1)
    end

    # The store context a verify_callback is given, as CRuby's
    # X509::StoreContext has it during that call: the certificate being
    # verified, its error and depth, and the chain built so far. It reads the
    # verification record its callback is in, so it is good only until the
    # callback returns: after that every reader and error= raise, as CRuby's
    # do ("STORE_CTX is out of scope!").
    class StoreContext
      # The record address lives in a one-element array, which copies of this
      # object share, so expiry reaches every copy and does not depend on
      # whether the wrapper is frozen.
      def initialize(slot = 0)
        @life = [slot]
      end

      def initialize_copy(_other)
        raise NoMethodError, "undefined method 'initialize_copy' for an instance of OpenSSL::X509::StoreContext"
      end

      def __expire
        @life[0] = 0
        nil
      end

      def __slot
        raise RuntimeError, "STORE_CTX is out of scope!" if @life[0] == 0
        @life[0]
      end

      def error
        Native.vstore_error(__slot)
      end

      def error=(code)
        Native.vstore_set_error(__slot, code)
        code
      end

      def error_string
        Native.vstore_error_string(__slot)
      end

      def error_depth
        Native.vstore_depth(__slot)
      end

      def current_cert
        der = Native.vstore_cert_der(__slot)
        der.empty? ? nil : Certificate.new(der)
      end

      def chain
        slot = __slot
        n = Native.vstore_chain_len(slot)
        return nil if n == 0
        certs = []
        i = 0
        while i < n
          certs << Certificate.new(Native.vstore_chain_der(slot, i))
          i += 1
        end
        certs
      end
    end

    class Certificate
      # Every certificate in a PEM string, in order: for a fullchain.pem, the
      # leaf and then the certificates that issued it. A DER string holds one
      # certificate, and answers an Array of that one, as in CRuby.
      def self.load(data)
        blob = Native.x509_load(data)
        raise CertificateError, Native.last_error if blob.empty?
        __unpack(blob)
      end

      # The certificates of a blob as x509_load lays them out, each a 4-byte
      # big-endian length and its DER; and such a blob of an Array's.
      def self.__unpack(blob)
        certs = []
        at = 0
        while at < blob.bytesize
          len = blob.byteslice(at, 4).unpack1("N")
          certs << new(blob.byteslice(at + 4, len))
          at += 4 + len
        end
        certs
      end

      def self.__pack(certs)
        out = "".b
        return out if certs.nil?
        raise TypeError, "wrong argument type #{certs.class} (expected Array)" unless certs.is_a?(Array)
        certs.each do |cert|
          raise OpenSSLError, "object in array not of class OpenSSL::X509::Certificate" unless cert.is_a?(Certificate)
          der = cert.to_der
          out << [der.bytesize].pack("N") << der
        end
        out
      end

      def self.__check(cert)
        return cert if cert.is_a?(Certificate)
        raise TypeError, "wrong argument type #{cert.nil? ? "nil" : cert.class} (expected OpenSSL/X509)"
      end

      # PEM or DER, as in CRuby, and the DER is what is kept; or nothing, for
      # a certificate to build, which is its fields until #sign.
      def initialize(data = nil)
        @fields = {}
        if data.nil?
          @der = nil
        else
          @der = Native.x509_der(data)
          raise CertificateError, Native.last_error if @der.empty?
        end
      end

      # A copy, as CRuby answers a new String each call: a caller that changes
      # what it was given does not change the certificate. A certificate that
      # has never been signed has no DER, and raises what CRuby raises.
      def to_der
        return @der.dup if @der
        der = Native.x509_build("", field_records, "", "", "")
        raise CertificateError, Native.last_error if der.empty?
        der
      end

      def to_pem
        Native.x509_pem(to_der)
      end

      def version = @der ? field("v").to_i : (@fields["v"] || "0").to_i

      def version=(version)
        n = version.to_int
        raise CertificateError, "version must be >= 0!" if n < 0
        change("v", n.to_s)
        version
      end

      def serial = BN.new(@der ? field("s") : (@fields["s"] || "0"))

      # An Integer or a BN, as CRuby's num_to_asn1integer takes: nothing is
      # converted, so a Float, a String or an object with #to_int is the
      # TypeError CRuby raises. An Integer goes to its text as it is; a Bignum
      # held in a boxed slot has no sp_int to pass through (#to_int raises
      # RangeError there outside --int-overflow=promote).
      def serial=(serial)
        raise TypeError, "Can't convert nil into Integer" if serial.nil?
        n = serial.is_a?(BN) ? serial.to_i : serial
        raise TypeError, "Cannot convert into OpenSSL::BN" unless n.is_a?(::Integer)
        change("s", n.to_s)
        serial
      end

      def subject = name_field("S")
      def issuer = name_field("I")

      def subject=(name)
        change("S", name_der(name))
        name
      end

      def issuer=(name)
        change("I", name_der(name))
        name
      end

      def not_before = time_field("b")
      def not_after = time_field("a")

      def not_before=(time)
        change("b", seconds(time).to_s)
        time
      end

      def not_after=(time)
        change("a", seconds(time).to_s)
        time
      end

      # The key the certificate carries, public only, as CRuby answers it.
      def public_key
        spki = @der ? field("k") : (@fields["k"] || "")
        raise CertificateError, "unable to load the certificate's public key" if spki.empty?
        PKey.read(spki)
      end

      def public_key=(key)
        change("k", spki(key))
        key
      end

      # The certificate's extensions, in its order, each a new Extension.
      def extensions
        blob = extension_records
        exts = []
        at = 0
        while at < blob.bytesize
          len = blob.byteslice(at, 4).unpack1("N")
          exts << Extension.new(blob.byteslice(at + 4, len))
          at += 4 + len
        end
        exts
      end

      def add_extension(ext)
        raise TypeError, "wrong argument type #{ext.nil? ? "nil" : ext.class} (expected OpenSSL/X509/EXTENSION)" unless ext.is_a?(Extension)
        change("x", extension_records + extension_record(ext))
        ext
      end

      # Every one is checked before the certificate changes, as in CRuby.
      def extensions=(exts)
        raise TypeError, "wrong argument type #{exts.nil? ? "nil" : exts.class} (expected Array)" unless exts.is_a?(Array)
        records = "".b
        exts.each do |ext|
          raise TypeError, "wrong argument (#{ext.class})! (Expected kind of OpenSSL::X509::Extension)" unless ext.is_a?(Extension)
          records << extension_record(ext)
        end
        change("x", records)
        exts
      end

      # The certificate as the C builds one from it: its DER, or its fields
      # while it has none.
      def __der = @der || ""
      def __fields = @der ? "" : field_records

      # The certificate's signature algorithm as OpenSSL names it
      # ("sha256WithRSAEncryption", "ecdsa-with-SHA384", "ED25519", ...).
      # An unsigned certificate has none, and raises OpenSSLError as CRuby does.
      def signature_algorithm
        raise OpenSSLError, "OBJ_obj2txt" unless @der
        out = Native.x509_field(@der, "g".ord)
        raise OpenSSLError, Native.last_error if out.empty?
        out
      end

      # Signs the certificate with the key's private half over the digest,
      # given by its name or as an OpenSSL::Digest, and answers self.
      def sign(key, digest)
        curve, bytes = key_material(key)
        raise ArgumentError, "private key is needed" unless key.private?
        md = digest.is_a?(OpenSSL::Digest) ? digest.name : OpenSSL.send(:comparison_string, digest)
        der = Native.x509_build(@der || "", @der ? "" : field_records, curve, bytes, md)
        raise CertificateError, Native.last_error if der.empty?
        @der = der
        @fields = {}
        self
      end

      # Whether the key's public half verifies the certificate's signature.
      def verify(key)
        rc = Native.x509_verify(to_der, spki(key))
        raise CertificateError, Native.last_error if rc < 0
        rc == 1
      end

      private

      # A change to a certificate with a DER is made to the DER; one without
      # is held until #sign builds the DER.
      def change(code, bytes)
        if @der
          der = Native.x509_build(@der, record(code, bytes), "", "", "")
          raise CertificateError, Native.last_error if der.empty?
          @der = der
        else
          @fields[code] = bytes
        end
      end

      # The extensions as the C reads them, each a 4-byte length and its DER.
      def extension_records
        return @fields["x"] || "".b unless @der
        blob = Native.x509_extensions(@der)
        raise CertificateError, Native.last_error if blob.empty?
        blob.byteslice(4, blob.bytesize - 4)
      end

      def extension_record(ext)
        der = ext.to_der
        [der.bytesize].pack("N") + der
      end

      def record(code, bytes) = "#{code}#{[bytes.bytesize].pack("N")}".b + bytes.b

      def field_records
        out = "".b
        @fields.each { |code, bytes| out << record(code, bytes) }
        out
      end

      def field(code)
        out = Native.x509_field(@der, code.ord)
        raise CertificateError, Native.last_error if out.empty? && code != "b" && code != "a"
        out
      end

      def name_field(code)
        der = @der ? field(code) : @fields[code]
        der.nil? ? Name.new : Name.new(der)
      end

      def time_field(code)
        secs = @der ? field(code) : (@fields[code] || "")
        raise ASN1::ASN1Error, "ASN1_TIME_to_tm" if secs.empty?
        Time.at(secs.to_i).utc
      end

      def name_der(name)
        raise TypeError, "wrong argument type #{name.class} (expected OpenSSL/X509/NAME)" unless name.is_a?(Name)
        name.to_der
      end

      def seconds(time)
        time.is_a?(Integer) ? time : time.to_i
      end

      # The SubjectPublicKeyInfo DER of an EC or RSA key's public half.
      def spki(key)
        if key.is_a?(PKey::EC)
          key.public_to_der
        elsif key.is_a?(PKey::RSA)
          key.public_key.to_der
        else
          raise TypeError, "wrong argument type #{key.class} (expected OpenSSL/PKey)"
        end
      end

      # A private key as the C takes it, as SSLContext hands one over: an EC
      # key as its curve and scalar, an RSA key as no curve and its PKCS#1
      # DER.
      def key_material(key)
        if key.is_a?(PKey::EC)
          [key.curve, key.private_key_bytes]
        elsif key.is_a?(PKey::RSA)
          ["", key.to_der]
        else
          raise TypeError, "wrong argument type #{key.class} (expected OpenSSL/PKey)"
        end
      end
    end
  end
end
