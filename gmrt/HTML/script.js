// ================= CONFIGURATION =================
const SERVICE_UUID = "3694afd1-e95e-4b52-bd3e-281179e638ab";
const CHARACTERISTIC_UUID = "c5e946c7-60d2-4eae-bf72-579b48406f4a";

// Global Variables
let bleDevice, bleServer, bleService, bleCharacteristic;
let isSequenceRunning = false;
let debounceTimer;

// UI Elements (will be populated on load)
let connectBtn, statusDisplay, consoleLog, leftArmPanel, rightArmPanel, runSeqBtn, stopSeqBtn, seqStatus;


// This waits for the page to fully load before running ANY JavaScript
document.addEventListener('DOMContentLoaded', () => {
    console.log("DOM fully loaded. Initializing dashboard...");

    // 1. Grab UI elements now that they definitely exist
    connectBtn = document.getElementById('connectBtn');
    statusDisplay = document.getElementById('connectionStatus');
    consoleLog = document.getElementById('consoleLog');
    leftArmPanel = document.getElementById('leftArmControls');
    rightArmPanel = document.getElementById('rightArmControls');
    runSeqBtn = document.getElementById('runSequenceBtn');
    stopSeqBtn = document.getElementById('stopSequenceBtn');
    seqStatus = document.getElementById('sequenceStatus');

    // 2. Generate Sliders
    const jointNames = ["Base", "Shoulder", "Elbow", "Wrist Pitch", "Gripper"];
    jointNames.forEach((name, i) => createSlider('L', name, i, leftArmPanel));
    jointNames.forEach((name, i) => createSlider('R', name, i, rightArmPanel));

    // 3. Attach Event Listeners to static buttons
    connectBtn.addEventListener('click', toggleConnection);
    runSeqBtn.addEventListener('click', runSequence);
    stopSeqBtn.addEventListener('click', stopSequence);

    log("Dashboard ready.");
});

// ================= UI GENERATION HELPERS =================
function createSlider(armPrefix, jointName, index, parentElement) {
    // Fallback if parent element is missing for some reason
    if (!parentElement) {
        console.error(`Cannot find panel for ${armPrefix} arm`);
        return;
    }

    const container = document.createElement('div');
    container.className = "flex flex-col";

    const labelRow = document.createElement('div');
    labelRow.className = "flex justify-between mb-1";

    const label = document.createElement('label');
    label.className = "text-sm font-medium text-gray-700";
    label.textContent = `${jointName} (J${index + 1})`;

    const valueDisplay = document.createElement('span');
    valueDisplay.className = "text-sm font-bold text-blue-600";
    valueDisplay.id = `${armPrefix}_val_${index}`;
    valueDisplay.textContent = "90°";

    labelRow.appendChild(label);
    labelRow.appendChild(valueDisplay);

    const slider = document.createElement('input');
    slider.type = "range";
    slider.min = "0";
    slider.max = "180";
    slider.value = "90";
    slider.className = "w-full h-2 bg-gray-200 rounded-lg appearance-none cursor-pointer"; // Tailwind classes for basic styling as backup
    slider.id = `${armPrefix}_slider_${index}`;

    slider.addEventListener('input', (e) => {
        document.getElementById(`${armPrefix}_val_${index}`).textContent = `${e.target.value}°`;
        sendCommandDebounced(armPrefix);
    });

    container.appendChild(labelRow);
    container.appendChild(slider);
    parentElement.appendChild(container);
}

// ================= BLE LOGIC =================
async function toggleConnection() {
    if (bleDevice && bleDevice.gatt.connected) {
        disconnect();
    } else {
        connect();
    }
}

async function connect() {
    try {
        log('Requesting Bluetooth Device...');
        bleDevice = await navigator.bluetooth.requestDevice({
            filters: [{ namePrefix: 'ESP32' }],
            optionalServices: [SERVICE_UUID]
        });
        bleDevice.addEventListener('gattserverdisconnected', onDisconnected);
        log('Connecting to GATT Server...');
        bleServer = await bleDevice.gatt.connect();
        log('Getting Service...');
        bleService = await bleServer.getPrimaryService(SERVICE_UUID);
        log('Getting Characteristic...');
        bleCharacteristic = await bleService.getCharacteristic(CHARACTERISTIC_UUID);
        log('Connected successfully!', 'success');
        updateStatus("Connected to Master Arm", true);
    } catch (error) {
        log(`Connection failed: ${error}`, 'error');
        updateStatus("Disconnected", false);
    }
}

function disconnect() {
    if (bleDevice && bleDevice.gatt.connected) bleDevice.gatt.disconnect();
    else onDisconnected();
}

function onDisconnected() {
    log('Disconnected.', 'error');
    updateStatus("Disconnected", false);
    bleCharacteristic = null;
    bleServer = null;
    stopSequence(); // Ensure sequence stops on disconnect
}

async function writeToBLE(dataString) {
    if (!bleCharacteristic) throw new Error("No BLE connection.");
    try {
        await bleCharacteristic.writeValue(new TextEncoder().encode(dataString));
    } catch (error) {
        log(`Write Error: ${error}`, 'error');
        if (!bleDevice.gatt.connected) onDisconnected();
        throw error;
    }
}

// ================= CONTROL LOGIC =================
function sendCommandDebounced(armPrefix) {
    clearTimeout(debounceTimer);
    debounceTimer = setTimeout(() => sendCommand(armPrefix), 50);
}

async function sendCommand(armPrefix) {
    let angles = [];
    for (let i = 0; i < 5; i++) {
        angles.push(document.getElementById(`${armPrefix}_slider_${i}`).value);
    }
    const cmd = `${armPrefix},${angles.join(',')}`;
    try {
        await writeToBLE(cmd);
        log(`Sent: ${cmd}`, 'success');
    } catch (e) { /* Error logged in writeToBLE */ }
}

// ================= AUTOMATION LOGIC =================
async function runSequence() {
    if (!bleCharacteristic) { log("Connect BLE first.", 'error'); return; }
    if (isSequenceRunning) return;

    const commands = document.getElementById('sequenceInput').value
        .split('\n').map(l => l.trim()).filter(l => l.length > 0);
    if (commands.length === 0) { log("Sequence empty.", 'error'); return; }

    isSequenceRunning = true;
    runSeqBtn.disabled = true;
    runSeqBtn.classList.add('opacity-50');
    stopSeqBtn.disabled = false;

    const delay = parseInt(document.getElementById('stepDelay').value) || 1000;
    log(`Starting ${commands.length} step sequence...`, 'info');

    for (let i = 0; i < commands.length; i++) {
        if (!isSequenceRunning) break;
        seqStatus.textContent = `Running step ${i + 1}/${commands.length}: "${commands[i]}"`;
        try {
            await writeToBLE(commands[i]);
            log(`Seq [${i + 1}/${commands.length}]: ${commands[i]}`, 'success');
        } catch (e) {
            log(`Sequence failed at step ${i + 1}`, 'error');
            isSequenceRunning = false; break;
        }
        if (i < commands.length - 1) await new Promise(r => setTimeout(r, delay));
    }
    finishSequence();
}

function stopSequence() {
    if (isSequenceRunning) {
        isSequenceRunning = false;
        log("Sequence stopped by user.", 'error');
    }
}

function finishSequence() {
    seqStatus.textContent = isSequenceRunning ? "Sequence complete." : "Sequence stopped.";
    isSequenceRunning = false;
    runSeqBtn.disabled = false;
    runSeqBtn.classList.remove('opacity-50');
    stopSeqBtn.disabled = true;
}

// ================= UI HELPERS =================
function log(msg, type = 'info') {
    const p = document.createElement('p');
    p.textContent = `> [${new Date().toLocaleTimeString()}] ${msg}`;
    if (type === 'error') p.classList.add('text-red-400');
    if (type === 'success') p.classList.add('text-green-400');
    consoleLog.appendChild(p);
    consoleLog.scrollTop = consoleLog.scrollHeight;
}

function updateStatus(text, connected) {
    statusDisplay.textContent = text;
    statusDisplay.className = connected ? 'text-green-600' : 'text-red-500';
    connectBtn.innerHTML = connected ? 'Disconnect' : '<svg xmlns="http://www.w3.org/2000/svg" class="h-6 w-6 mr-2" fill="none" viewBox="0 0 24 24" stroke="currentColor"><path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M13.828 10.172a4 4 0 00-5.656 0l-4 4a4 4 0 105.656 5.656l1.102-1.101m-.758-4.899a4 4 0 005.656 0l4-4a4 4 0 00-5.656-5.656l-1.1 1.1" /></svg> Connect via BLE';
    connectBtn.className = connected ? 'bg-red-600 hover:bg-red-700 text-white font-bold py-3 px-6 rounded-lg transition duration-300 flex items-center' : 'bg-blue-600 hover:bg-blue-700 text-white font-bold py-3 px-6 rounded-lg transition duration-300 flex items-center';
}