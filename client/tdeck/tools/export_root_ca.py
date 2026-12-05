"""Export the trust anchor for a verified HTTPS endpoint. Requires Python 3.13+."""
import argparse
import hashlib
from pathlib import Path
import socket
import ssl
from urllib.parse import urlsplit


def root_certificate(endpoint, cafile=None):
    url = urlsplit(endpoint)
    if url.scheme != "https" or not url.hostname or url.username or url.password:
        raise ValueError("Supply the HTTPS endpoint without embedded credentials.")
    context = ssl.create_default_context(cafile=cafile)
    context.verify_flags &= ~ssl.VERIFY_X509_PARTIAL_CHAIN
    with socket.create_connection((url.hostname, url.port or 443), timeout=12) as sock:
        with context.wrap_socket(sock, server_hostname=url.hostname) as tls:
            chain = tls.get_verified_chain()
    root = chain[-1]
    if root not in context.get_ca_certs(binary_form=True):
        raise ValueError("The verified chain did not end at a CA in the local trust store.")
    return root


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("endpoint")
    parser.add_argument("--trust", help="PEM root supplied by your private CA administrator")
    parser.add_argument("--output", type=Path, default=Path("ca.pem"))
    args = parser.parse_args()
    if not hasattr(ssl.SSLSocket, "get_verified_chain"):
        parser.exit(1, "Python 3.13 or newer is required.\n")
    try:
        root = root_certificate(args.endpoint, args.trust)
        with args.output.open("x", encoding="ascii") as output:
            output.write(ssl.DER_cert_to_PEM_cert(root))
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    print(f"{args.output}  SHA-256 {hashlib.sha256(root).hexdigest()}")


if __name__ == "__main__":
    main()
