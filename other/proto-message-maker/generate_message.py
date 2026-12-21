# I won't build the test payloads by hand anymore, so im cheating with the real schema and library
# yes this is repetitive, yes this doesnt use argv, yes this is not a CLI with clean piping around, but i can copy paste fine
import capnp
capnp.remove_import_hook()

"""
struct ConnectionResponse @0xdbaa9d03d52b62dc {
    result :union {
        error @0 :ConnectionError;
        connectionDetails @1 :ConnectionDetails;
    }
}
struct ConnectionError @0xf5f383d2785edb86 {
    cause @0 :Text;
    # How long should this connection wait to retry in ns
    retryAfter @1 :Int64;
    shouldRetry @2 :Bool;
}
struct ConnectionDetails @0xb5f39f082b9ac18a {
    # identifier of this connection
    uuid @0 :Data;
    # airport code of the colo where this connection landed
    locationName @1 :Text;
    # tells if the tunnel is remotely managed
    tunnelIsRemotelyManaged @2: Bool;
}
"""
tunnel_capnp = capnp.load('tunnelrpc.capnp')


# for now this generates a ConnectionResponse with ConnectionDetails
"""
expected outputs for this one:
- remotely_managed: false
- uuid: abdefafafafaeaaaa1
- locationName: DOG
"""
conn_res = tunnel_capnp.ConnectionResponse.new_message()
conn_details = tunnel_capnp.ConnectionDetails.new_message(uuid=bytes.fromhex("abdefafafafaeaaaa1"), locationName="DOG", tunnelIsRemotelyManaged=False)
conn_res.result.connectionDetails = conn_details

serialized_output = conn_res.to_bytes()
print(serialized_output.hex(" "))


"""
this one should show:
- cause: "skibidi toilet"
- retryAfter: 123
- shouldRetry: true
"""
conn_res_2 = tunnel_capnp.ConnectionResponse.new_message()
conn_error = tunnel_capnp.ConnectionError.new_message(cause="skibidi toilet", retryAfter=123, shouldRetry=True)
conn_res_2.result.error = conn_error

print("")
serialized_output = conn_res_2.to_bytes()
print(serialized_output.hex(" "))

