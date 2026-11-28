"""Generate Frontage artwork through the local ComfyUI HTTP API and built-in nodes."""
import argparse
import functools
import json
from pathlib import Path
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid


def workflow(prompt, seed, width, height, prefix):
    return {
        "1": {"class_type": "UNETLoader", "inputs": {"unet_name": "flux-2-klein-4b-fp8.safetensors", "weight_dtype": "default"}},
        "2": {"class_type": "CLIPLoader", "inputs": {"clip_name": "qwen_3_4b.safetensors", "type": "flux2", "device": "default"}},
        "3": {"class_type": "VAELoader", "inputs": {"vae_name": "flux2-vae.safetensors"}},
        "4": {"class_type": "CLIPTextEncode", "inputs": {"clip": ["2", 0], "text": prompt}},
        "5": {"class_type": "ConditioningZeroOut", "inputs": {"conditioning": ["4", 0]}},
        "6": {"class_type": "CFGGuider", "inputs": {"model": ["1", 0], "positive": ["4", 0], "negative": ["5", 0], "cfg": 1.0}},
        "7": {"class_type": "RandomNoise", "inputs": {"noise_seed": seed}},
        "8": {"class_type": "KSamplerSelect", "inputs": {"sampler_name": "euler"}},
        "9": {"class_type": "Flux2Scheduler", "inputs": {"steps": 4, "width": width, "height": height}},
        "10": {"class_type": "EmptyFlux2LatentImage", "inputs": {"width": width, "height": height, "batch_size": 1}},
        "11": {"class_type": "SamplerCustomAdvanced", "inputs": {"noise": ["7", 0], "guider": ["6", 0], "sampler": ["8", 0],
            "sigmas": ["9", 0], "latent_image": ["10", 0]}},
        "12": {"class_type": "VAEDecode", "inputs": {"samples": ["11", 0], "vae": ["3", 0]}},
        "13": {"class_type": "SaveImage", "inputs": {"images": ["12", 0], "filename_prefix": prefix}},
    }


def request_json(server, route, data=None):
    payload = None if data is None else json.dumps(data, ensure_ascii=False).encode("utf-8")
    request = urllib.request.Request(server.rstrip("/") + route, data=payload,
        headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(request, timeout=60) as response:
            return json.load(response)
    except urllib.error.HTTPError as error:
        raise RuntimeError(error.read().decode("utf-8", errors="replace")) from error


@functools.lru_cache(maxsize=2)
def node_information(server):
    return request_json(server, "/object_info")


def ui_workflow(server, graph):
    information = node_information(server)
    positions = {"1": [-900, -250], "2": [-900, 80], "3": [-900, 420], "4": [-500, 80],
        "5": [-100, 250], "6": [250, 20], "7": [-100, -350], "8": [250, -350],
        "9": [250, 300], "10": [250, 530], "11": [600, -180], "12": [950, -180], "13": [1300, -180]}
    nodes, links = {}, []
    for order, (key, definition) in enumerate(graph.items()):
        kind = definition["class_type"]
        info = information[kind]
        node = {"id": int(key), "type": kind, "pos": positions[key], "size": [320, 210 if kind == "CLIPTextEncode" else 160],
            "flags": {}, "order": order, "mode": 0, "inputs": [], "outputs": [],
            "properties": {"Node name for S&R": kind}, "widgets_values": []}
        for index, output_type in enumerate(info.get("output", [])):
            names = info.get("output_name", info["output"])
            node["outputs"].append({"name": names[index], "type": output_type, "links": [], "slot_index": index})
        for section in ("required", "optional"):
            for name, specification in info.get("input", {}).get(section, {}).items():
                if name not in definition["inputs"]:
                    continue
                value = definition["inputs"][name]
                if isinstance(value, list) and len(value) == 2 and str(value[0]) in graph:
                    node["inputs"].append({"name": name, "type": specification[0], "link": None})
                else:
                    node["widgets_values"].append(value)
                    if len(specification) > 1 and specification[1].get("control_after_generate"):
                        node["widgets_values"].append("fixed")
        nodes[key] = node
    for key, definition in graph.items():
        for slot, input_info in enumerate(nodes[key]["inputs"]):
            source, source_slot = definition["inputs"][input_info["name"]]
            link_id = len(links) + 1
            input_info["link"] = link_id
            nodes[str(source)]["outputs"][source_slot]["links"].append(link_id)
            links.append([link_id, int(source), source_slot, int(key), slot, input_info["type"]])
    return {"last_node_id": max(map(int, graph)), "last_link_id": len(links), "nodes": list(nodes.values()),
        "links": links, "groups": [], "config": {}, "extra": {"ds": {"scale": 0.5, "offset": [950, 450]}}, "version": 0.4}


def generate(server, prompt, seed, width, height, output, name, timeout=1200):
    output = Path(output)
    if output.exists():
        raise FileExistsError(f"Choose a new output path to preserve existing artwork: {output}")
    graph = workflow(prompt, seed, width, height, "frontage/" + name)
    visual_graph = ui_workflow(server, graph)
    started = time.monotonic()
    receipt = request_json(server, "/prompt", {"prompt": graph, "client_id": str(uuid.uuid4()),
        "extra_data": {"extra_pnginfo": {"workflow": visual_graph}}})
    prompt_id = receipt["prompt_id"]
    print(f"Queued {name}: {prompt_id}", flush=True)
    deadline = started + timeout
    next_report = started + 30
    while time.monotonic() < deadline:
        history = request_json(server, "/history/" + prompt_id).get(prompt_id)
        if history:
            status = history.get("status", {})
            if status.get("status_str") == "error":
                raise RuntimeError(json.dumps(status.get("messages", []), ensure_ascii=False))
            images = history.get("outputs", {}).get("13", {}).get("images", [])
            if images:
                image = images[0]
                query = urllib.parse.urlencode({key: image[key] for key in ("filename", "subfolder", "type")})
                with urllib.request.urlopen(server.rstrip("/") + "/view?" + query, timeout=60) as response:
                    pixels = response.read()
                if not pixels.startswith(b"\x89PNG\r\n\x1a\n"):
                    raise ValueError("ComfyUI returned a non-PNG artifact")
                actual_width = int.from_bytes(pixels[16:20], "big")
                actual_height = int.from_bytes(pixels[20:24], "big")
                if (actual_width, actual_height) != (width, height):
                    raise ValueError(f"Unexpected generated dimensions: {actual_width}x{actual_height}")
                output.parent.mkdir(parents=True, exist_ok=True)
                output.write_bytes(pixels)
                output.with_suffix(".workflow.json").write_text(json.dumps(visual_graph, ensure_ascii=False, indent=2), encoding="utf-8")
                metadata = {"generator": "local ComfyUI / FLUX.2 klein 4B FP8", "prompt_id": prompt_id,
                    "prompt": prompt, "seed": seed, "width": width, "height": height,
                    "elapsed_seconds": round(time.monotonic() - started, 2), "workflow": graph,
                    "source_image": image}
                output.with_suffix(".json").write_text(json.dumps(metadata, ensure_ascii=False, indent=2), encoding="utf-8")
                print(f"Saved {output} ({metadata['elapsed_seconds']} seconds)", flush=True)
                return metadata
        if time.monotonic() >= next_report:
            print(f"Generating {name}: {time.monotonic() - started:.0f} seconds", flush=True)
            next_report = time.monotonic() + 30
        time.sleep(1)
    raise TimeoutError(f"Local generation timed out: {prompt_id}; it remains visible in ComfyUI history")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", default="http://127.0.0.1:8188")
    parser.add_argument("--prompt-file", required=True, type=Path)
    parser.add_argument("--seed", type=int, default=110401)
    parser.add_argument("--width", type=int, default=1024)
    parser.add_argument("--height", type=int, default=1024)
    parser.add_argument("--name", default="preview")
    parser.add_argument("--out", required=True, type=Path)
    export = parser.add_mutually_exclusive_group()
    export.add_argument("--workflow-only", action="store_true")
    export.add_argument("--ui-workflow-only", action="store_true")
    args = parser.parse_args()
    if min(args.width, args.height) < 256 or args.width % 16 or args.height % 16:
        parser.error("Image dimensions must be multiples of 16 and at least 256")
    prompt = args.prompt_file.read_text(encoding="utf-8").strip()
    if args.workflow_only or args.ui_workflow_only:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        graph = workflow(prompt, args.seed, args.width, args.height, "frontage/" + args.name)
        if args.ui_workflow_only:
            graph = ui_workflow(args.server, graph)
        args.out.write_text(json.dumps(graph, ensure_ascii=False, indent=2), encoding="utf-8")
    else:
        generate(args.server, prompt, args.seed, args.width, args.height, args.out, args.name)


if __name__ == "__main__":
    main()
